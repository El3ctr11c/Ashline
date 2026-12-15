#include "effects.hpp"
#include "flight.hpp"
using namespace std;
Effects::Effects() {
  SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
  if (SDL_InitSubSystem(SDL_INIT_AUDIO))
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                       nullptr, nullptr);
  if (stream)
    SDL_ResumeAudioStreamDevice(stream);
}
void Effects::close() {
  if (stream)
    SDL_DestroyAudioStream(stream);
  stream = nullptr;
}
void Effects::toggle() {
  muted = !muted;
  if (stream)
    SDL_SetAudioStreamGain(stream, muted ? 0 : volume);
}
void Effects::cue(Cue type, float pan, float gain) {
  if (stream && voices.size() < 32)
    voices.push_back({type, pan, gain});
}
void Effects::update(Game &g, string id) {
  if (!stream)
    return;
  auto &p = g.people.at(id);
  double rain = rainfall(g.clock);
  if (rain &&
      g.w.snowy(floor(p.x), floor(p.z), g.w.height(floor(p.x), floor(p.z))))
    rain *= .08;
  if (rain && g.w.sheltered(p.feet()))
    rain *= .18;
  if (thunderstorm(g.clock) && g.clock % 1800 >= 85 && g.clock % 1800 < 115 &&
      lastStorm != g.clock / 1800) {
    cue(Cue::Thunder, .24, .54);
    lastStorm = g.clock / 1800;
  }
  double river =
      g.w.rivers ? max(0., 1. - max(0., g.w.bank(p.x, p.z)) / 10.) : 0;
  // Near the sea, surf: the water noise swells and fades every few seconds
  // like waves breaking.
  if (double shore = g.w.sea(p.x, p.z); shore > 0)
    river =
        max(river, min(1., shore * 3) *
                       (.45 + .4 * pow(.5 + .5 * sin(g.clock / 60. * 1.1), 3)));
  double cs = cos(p.in.yaw), sn = sin(p.in.yaw);
  auto spatial = [&](Cell q) {
    double x = q[0] + .5 - p.x, z = q[2] + .5 - p.z,
           d = hypot(hypot(x, z), q[1] - p.y);
    return pair{(x * cs + z * sn) / (1 + d), 1 / (1 + .055 * d * d)};
  };
  if (g.w.bursts.empty())
    lastBurst = -1;
  else if (g.w.bursts.back().start != lastBurst) {
    lastBurst = g.w.bursts.back().start;
    for (auto &b : g.w.bursts)
      if (b.start == lastBurst) {
        auto [pan, gain] = spatial(b.center);
        cue(Cue::Blast, pan, sqrt(gain));
      }
  }
  double drone = 0;
  for (auto &[name, pilot] : g.people)
    if (pilot.helm >= 0)
      drone += .023 *
               max(0., 1. - hypot(pilot.x - p.x, pilot.z - p.z, pilot.y - p.y) /
                                72.);
  for (auto &[name, player] : g.people) {
    auto [it, fresh] = last.try_emplace(name, player.serial);
    if (!fresh && it->second != player.serial) {
      auto [pan, gain] = spatial(player.fx == Cue::RifleImpact ? player.feet()
                                                               : player.impact);
      cue(player.fx, pan, name == id ? 1 : gain);
      it->second = player.serial;
    }
  }
  if (started && !p.creative && abs(p.vy) < .001) {
    stride += hypot(p.x - px, p.z - pz);
    if (stride > 1.8) {
      auto q = p.feet();
      q[1]--;
      int b = g.w.get(q);
      cue(b == Plank || b == Log    ? Cue::Wood
          : b == Grass || b == Soil ? Cue::Footstep
                                    : Cue::Break,
          0, .35);
      stride = 0;
    }
  }
  px = p.x;
  pz = p.z;
  started = true;

  // Ambience: which background sounds fit this place and time.
  {
    double sky = cos(g.w.sunTime(g.clock) * 6.283185307 / dayTicks),
           day = clamp((sky + .18) * 2.2, 0., 1.), wet = rainfall(g.clock);
    int ground = g.w.height(floor(p.x), floor(p.z));
    bool snowy = g.w.snowy(floor(p.x), floor(p.z), ground),
         desert =
             g.w.biomes && g.w.biome(floor(p.x), floor(p.z)) == Biome::Desert;
    // Deep underground the outside world goes quiet.
    double outside = clamp(1 - (ground - 3 - p.y) / 6, 0., 1.);
    Ambience::Levels l;
    double life = (1 - wet) * outside * (desert ? .3 : 1);
    l.birds = day * life * (snowy ? .2 : 1);
    l.crickets = (1 - day) * life * (snowy ? 0 : 1);
    l.owls = (1 - day) * life * (desert ? 0 : 1);
    double nearest = 25;
    for (auto &[pos, m] : g.w.machines)
      if (m.type == Campfire && m.charge) {
        double d = hypot(pos[0] + .5 - p.x, pos[1] - p.y, pos[2] + .5 - p.z);
        if (d < nearest) {
          nearest = d;
          auto [pan, gain] = spatial(pos);
          l.fire = 1 / (1 + .08 * d * d);
          l.firePan = pan;
        }
      }
    l.height = clamp((p.y - 34) / 20, 0., 1.) * outside;
    ambience.set(l);
  }
  double hum[2] = {}, water[2] = {};
  for (auto &[pos, m] : g.w.machines) {
    if (!m.active || abs(pos[0] - p.x) > 24 || abs(pos[2] - p.z) > 24)
      continue;
    auto [pan, gain] = spatial(pos);
    double *bus = m.type == Pipe || m.type == Tank ? water : hum;
    if (bus == hum && m.type != Wind &&
        !(m.active == 1 && (m.type == Generator || m.type == Press ||
                            m.type == Drill || m.type == Belt)))
      continue;
    bus[0] += gain * (1 - pan);
    bus[1] += gain * (1 + pan);
  }
  constexpr double tau = 6.283185307;
  // Queue a short stereo mix independent of frame rate and music decoding.
  while (SDL_GetAudioStreamQueued(stream) >= 0 &&
         SDL_GetAudioStreamQueued(stream) < 24576) {
    float data[1024];
    for (int i = 0; i < 512; i++) {
      time += 1. / 48000;
      double white = 2. * rng() / rng.max() - 1;
      wind += .014 * (white - wind);
      noise += .19 * (white - noise);
      double low = .035 * sin(tau * 53 * time) + .014 * sin(tau * 107 * time) +
                   .045 * noise;
      double mix[2];
      for (int ch = 0; ch < 2; ch++)
        mix[ch] = wind * (.14 + .06 * sin(.55 * time)) +
                  min(1., hum[ch]) * low * (.72 + .28 * sin(time * 14)) +
                  min(1., water[ch] + river) * .085 * noise +
                  drone * sin(tau * 68 * time) * (.7 + .3 * sin(27 * time)) +
                  rain * (white * .019 + noise * .023);
      ambience.sample(time, white, noise, wind, mix);
      for (auto &v : voices) {
        double t = v.frame++ / 48000., a = 0;
        switch (v.type) {
        case Cue::Break:
          a = (.32 * noise + .15 * sin(tau * 142 * t)) * exp(-24 * t);
          break;
        case Cue::Place:
          a = (.29 * sin(tau * 85 * t) + .18 * noise) * exp(-22 * t);
          break;
        case Cue::Wood:
          a = (.14 * sin(tau * 238 * t) + .11 * sin(tau * 353 * t) +
               noise * .24) *
              exp(-26 * t);
          break;
        case Cue::Footstep:
          a = (noise * .31 + wind * .27) * exp(-17 * t);
          break;
        case Cue::Pulse:
        case Cue::Nova:
          a = .2 *
              sin(tau * (v.type == Cue::Pulse ? 280 : 160) *
                  (1 - exp(-6 * t))) *
              exp(-12 * t);
          break;
        case Cue::FluxCannon:
          a = (.26 * sin(tau * (92 * t + 7 * (1 - exp(-28 * t)))) +
               .25 * wind) *
              exp(-8 * t);
          break;
        case Cue::RifleImpact:
        case Cue::Rifle:
          a = .55 * white * exp(-65 * t) +
              (.38 * noise + .22 * sin(tau * 88 * t)) * exp(-12 * t);
          break;
        case Cue::Sword:
        case Cue::Spear:
        case Cue::Knife:
          a = .32 * noise * sin(min(3.14159, t * 19)) * exp(-6 * t);
          break;
        case Cue::CometRocket:
        case Cue::EmberRocket:
          a = (.26 * noise +
               .16 * sin(tau * (v.type == Cue::CometRocket ? 94 : 64) *
                         (t + 3 * t * t))) *
              exp(-10 * t);
          break;
        case Cue::Thunder:
          a = (wind * 1.12 + .08 * sin(6.28 * (39 * t + 6 * sin(t * 2)))) *
              (.63 + .37 * cos(t * 11)) * exp(-1.32 * t);
          break;
        case Cue::Blast:
          a = (.55 * wind + .23 * noise +
               .3 * sin(tau * (45 * t + 4 * (1 - exp(-25 * t))))) *
              exp(-4.7 * t);
          break;
        default: // Click, Creative: a short beep
          a = .11 * sin(tau * (v.type == Cue::Creative ? 720 : 480) * t) *
              exp(-30 * t);
        }
        a *= v.gain * min(1., t * 600);
        mix[0] += a * (1 - v.pan);
        mix[1] += a * (1 + v.pan);
      }
      for (int ch = 0; ch < 2; ch++)
        data[2 * i + ch] = tanh(mix[ch]);
    }
    erase_if(voices, [](auto &v) {
      return v.frame > (v.type == Cue::Thunder ? 135000
                        : v.type == Cue::Blast ? 48000
                                               : 17000);
    });
    if (!SDL_PutAudioStreamData(stream, data, sizeof(data)))
      break;
  }
}
