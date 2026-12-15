#include "audio/effects.hpp"
#include "sim/flight.hpp"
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
void Effects::cue(Cue type, float pan, float gain, float pitch) {
  if (stream && voices.size() < 32)
    voices.push_back({type, pan, gain, 0, pitch});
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
  double look = p.in.yaw + (p.aboard >= 0 ? g.w.ships[p.aboard].yaw : 0);
  double cs = cos(look), sn = sin(look);
  auto spatial = [&](Cell q) {
    double x = q[0] + .5 - p.x, z = q[2] + .5 - p.z,
           d = hypot(hypot(x, z), q[1] - p.y);
    return pair{(x * cs + z * sn) / (1 + d), 1 / (1 + .055 * d * d)};
  };
  for (auto &[home, r] : g.w.walkers) {
    if (r.sound == Cue::None)
      continue;
    auto [pan, gain] = spatial({int(floor(r.x)), home[1] + 2, int(floor(r.z))});
    cue(r.sound, pan, sqrt(gain) * 1.6);
    r.sound = Cue::None;
  }
  // A ship whose hull gave out: one long tearing roar, not every blast.
  bool wreck = false;
  for (size_t i = 0; i < g.w.ships.size(); i++) {
    auto &s = g.w.ships[i];
    if (afloat[i] && !s.built && s.hull == 0) {
      auto [pan, gain] = spatial(cellAt({s.x, s.y, s.z}));
      cue(Cue::Wreck, pan, sqrt(gain) * 2);
      wreck = true;
    }
    afloat[i] = s.built;
  }
  if (g.w.bursts.empty())
    lastBurst = -1;
  else if (wreck)
    lastBurst = g.w.bursts.back().start;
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
    if (pilot.piloting())
      drone += (.012 + .016 * abs(g.w.ships[pilot.aboard].throttle)) *
               max(0., 1. - hypot(pilot.x - p.x, pilot.z - p.z, pilot.y - p.y) /
                                72.);
  for (auto &[name, player] : g.people) {
    auto [it, fresh] = last.try_emplace(name, player.serial);
    if (!fresh && it->second != player.serial) {
      auto [pan, gain] = spatial(player.fx == Cue::RifleImpact ? player.feet()
                                                               : player.impact);
      float pitch = 1;
      if (player.fx == Cue::Rifle || player.fx == Cue::RifleImpact) {
        pitch = player.operatingTurret()                ? .76f
                : player.shotTool == Tool::SparkPistol  ? 1.32f
                : player.shotTool == Tool::StormCarbine ? 1.15f
                : player.shotTool == Tool::AK47         ? 1.04f
                                                        : .9f;
        pitch *= .975f + .05f * float(rng()) / rng.max();
      }
      cue(player.fx, pan, name == id ? 1 : gain, pitch);
      it->second = player.serial;
    }
  }
  // Aboard, only steps taken on the deck count, not the ship's flight.
  bool onDeck = p.aboard >= 0;
  if (onDeck && (p.station >= 0 || !(p.in.keys & Move::Walking)))
    px = p.x, pz = p.z;
  if (started && !p.creative && abs(p.vy) < .001) {
    stride += min(.2, hypot(p.x - px, p.z - pz));
    if (stride > 1.8) {
      auto q = p.feet();
      q[1]--;
      int b = g.w.get(q);
      cue(onDeck || b == Plank || b == Log ? Cue::Wood
          : b == Grass || b == Soil        ? Cue::Footstep
                                           : Cue::Break,
          0, .35);
      stride = 0;
    }
  }
  px = p.x;
  pz = p.z;
  started = true;

  // A hurt animal cries out (in a higher voice) as soon as it is hit.
  for (auto &[id, wound] : g.w.wounds) {
    auto [it, fresh] = hurtHeard.try_emplace(id, wound.since);
    if (!fresh && it->second == wound.since)
      continue;
    it->second = wound.since;
    Species k = g.w.species(id[0], id[1], id[2]);
    Cue call = k == Species::Cow        ? Cue::Moo
               : k == Species::Pig      ? Cue::Oink
               : k == Species::Sheep    ? Cue::Baa
               : k == Species::Squirrel ? Cue::Chitter
                                        : Cue::None;
    if (call == Cue::None)
      continue;
    auto [pan, gain] = spatial(cellAt({wound.fromX, p.y + 1, wound.fromZ}));
    cue(call, pan, sqrt(gain), id[2] == 3 ? 1.8f : 1.25f);
  }
  erase_if(hurtHeard, [&](auto &e) { return !g.w.wounds.contains(e.first); });

  // Animal calls: a few times a second, each nearby cow, pig, sheep or
  // squirrel may call out, more often when spooked. Calls come from where
  // the animal is, and the young sound higher.
  if (time >= nextCall) {
    nextCall = time + .25;
    uniform_real_distribution<double> roll(0, 1);
    for (auto &a : g.w.wildlife(p.x, p.z, g.clock)) {
      Species k = a.species();
      Cue call = k == Species::Cow        ? Cue::Moo
                 : k == Species::Pig      ? Cue::Oink
                 : k == Species::Sheep    ? Cue::Baa
                 : k == Species::Squirrel ? Cue::Chitter
                                          : Cue::None;
      double d = hypot(a.feet[0] - p.x, a.feet[2] - p.z);
      if (call == Cue::None || a.dead || d > 32)
        continue;
      // Chance per check: about one call every 20 s each when calm (pigs
      // and squirrels chatter more), every 2 s when fleeing.
      double chance = k == Species::Squirrel
                          ? (a.activity == Activity::Fleeing ? .03 : .005)
                      : a.activity == Activity::Fleeing ? .12
                      : k == Species::Pig               ? .02
                                                        : .012;
      if (roll(rng) > chance)
        continue;
      auto [pan, gain] =
          spatial({int(floor(a.feet[0])), int(floor(a.feet[1] + 1)),
                   int(floor(a.feet[2]))});
      cue(call, pan, .9 * sqrt(gain),
          float((a.young() ? 1.5 : 1) * (.92 + .16 * roll(rng))));
    }
  }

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
        case Cue::RobotDamage: {
          // Chassis impact, short electrical crackle and a falling servo tone.
          double u = max(0., t - .032);
          a = (.52 * noise + .29 * white) * exp(-68 * t) +
              (.32 * sin(tau * 184 * t) + .19 * sin(tau * 749 * t) +
               .12 * sin(tau * 1291 * t)) *
                  exp(-21 * t) +
              .22 * sin(tau * (190 * u + 18 * (1 - exp(-26 * u)))) *
                  exp(-12 * u) +
              .13 * white * max(0., sin(tau * 39 * t)) * exp(-17 * t);
          break;
        }
        case Cue::Break:
          a = (.32 * noise + .15 * sin(tau * 142 * t)) * exp(-24 * t);
          break;
        case Cue::Splash: // a slosh of water, then two bubbles
          a = (.34 * noise + .12 * white) * exp(-9 * t) * min(1., t * 60) +
              .1 * sin(tau * (520 + 900 * t) * t) *
                  exp(-30 * max(0., t - .08)) * (t > .08) +
              .07 * sin(tau * (760 + 1200 * t) * t) *
                  exp(-34 * max(0., t - .17)) * (t > .17);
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
        case Cue::Rifle: {
          // A short broadband attack over a falling bass note, then two
          // diffuse reflections. The tail stays quiet under repeated shots.
          double u = t * v.pitch;
          double attack = (.82 * white + .42 * noise) * exp(-100 * u);
          double bass = sin(tau * (64 * u + 2.9 * (1 - exp(-55 * u))));
          double body = (.47 * bass + .96 * noise + .52 * wind) * exp(-17 * u);
          double tail = (.37 * noise + .62 * wind) * exp(-5 * u);
          for (double start : {.065, .144})
            if (u > start)
              tail += (.29 * noise + .5 * wind) * exp(-22 * (u - start));
          a = attack + body + tail;
          break;
        }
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
        case Cue::Cannon: // a crack, then a deep thump rolling away
          a = .78 * white * exp(-80 * t) + .65 * noise * exp(-11 * t) +
              (.56 * sin(tau * (38 * t + 3 * (1 - exp(-30 * t)))) +
               .45 * wind) *
                  exp(-5.5 * t);
          break;
        case Cue::Punch: // a dull thump
          a = (.45 * sin(tau * (95 - 40 * t) * t) + .3 * wind) * exp(-28 * t) +
              .18 * noise * exp(-80 * t);
          break;
        case Cue::Clank: // struck iron: partials that don't line up
          a = (.16 * sin(tau * 523 * t) + .11 * sin(tau * 1371 * t) +
               .07 * sin(tau * 2213 * t)) *
                  exp(-14 * t) +
              .2 * noise * exp(-60 * t);
          break;
        case Cue::Wreck: // the blast, then the frame groaning as it goes
          a = (.6 * wind + .25 * noise) * exp(-1.6 * t) +
              .12 * sin(tau * (70 + 25 * sin(t * 3)) * t) * exp(-1.2 * t) *
                  min(1., t * 3);
          break;
        case Cue::Blast:
          a = (.55 * wind + .23 * noise +
               .3 * sin(tau * (45 * t + 4 * (1 - exp(-25 * t))))) *
              exp(-4.7 * t);
          break;
        // --- Animal calls. A voice is a buzzy source (a sum of harmonics,
        // like vocal cords) shaped by a "formant": a band of loudest
        // frequencies, like a mouth. Moving the formant changes the vowel.
        case Cue::Moo: { // "mmm-OOO": a low voice whose mouth opens
          double p = v.pitch, f = 0;
          // Pitch rises, then sags; phase is the integral of frequency.
          double phase =
              p * (118 * t + 25 * 1.3 / M_PI * (1 - cos(M_PI * t / 1.3)) -
                   9 * t * t);
          double mouth = 280 + 420 * sin(min(M_PI, t * 2.6)); // formant
          for (int k = 1; k <= 10; k++) {
            double hz = k * 120 * p, near = (hz - mouth) / 260;
            f += sin(tau * k * phase) / k * exp(-near * near);
          }
          a = .5 * f * min(1., t * 8) * max(0., 1 - t / 1.45);
          break;
        }
        case Cue::Baa: { // "baa-a-a": a nasal bleat that wobbles
          double p = v.pitch, f = 0;
          double phase = p * (360 * t - 40 * t * t);
          double wobble = .55 + .45 * sin(tau * 21 * t); // the shake
          for (int k = 1; k <= 8; k++) {
            double hz = k * 360 * p, near = (hz - 1050) / 450;
            f += sin(tau * k * phase) / k * exp(-near * near);
          }
          a = .38 * f * wobble * min(1., t * 14) * max(0., 1 - t / .8);
          break;
        }
        case Cue::Oink: { // two or three quick, rough grunts
          double p = v.pitch, f = 0;
          double each = fmod(t, .17), which = floor(t / .17);
          if (which < (p > 1.2 ? 3 : 2) && each < .11) {
            double phase = p * (170 * each + 150 * each * each);
            for (int k = 1; k <= 7; k++) {
              double hz = k * 170 * p, near = (hz - 520) / 300;
              f += sin(tau * k * phase) / k * exp(-near * near);
            }
            a = (.45 * f + .12 * noise) * sin(M_PI * each / .11);
          }
          break;
        }
        case Cue::Chitter: { // fast, high squeaks
          double each = fmod(t * 15, 1.);
          if (t < .7 && each < .35)
            a = .16 * sin(tau * v.pitch * (2900 + 900 * each) * t) *
                sin(M_PI * each / .35);
          break;
        }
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
      return v.frame > (v.type == Cue::Thunder                       ? 135000
                        : v.type == Cue::Moo || v.type == Cue::Wreck ? 72000
                        : v.type == Cue::Blast || v.type == Cue::Rifle ||
                                v.type == Cue::RifleImpact ||
                                v.type == Cue::Cannon || v.type == Cue::Baa ||
                                v.type == Cue::Chitter
                            ? 48000
                            : 17000);
    });
    if (!SDL_PutAudioStreamData(stream, data, sizeof(data)))
      break;
  }
}
