// ===========================================================================
//  ambience.cpp  —  birds, crickets, owls, fire crackle and high wind
// ===========================================================================
//  A sound is a list of numbers ("samples"), 48000 per second, each the
//  position of the speaker cone between -1 and 1. A sine wave
//  sin(2 pi f t) is a pure tone of f Hz; multiplying it by an "envelope"
//  that rises and falls shapes it into a note. Everything here is built
//  from that, plus noise:
//
//    birds    short whistles that slide in pitch, in little songs
//    crickets a high tone switched on and off in quick triplets
//    owls     a low, soft, slightly falling "hoo"
//    fire     random pops (noise that dies away fast) over a soft rumble
//    wind     the mixer's wind noise, louder and gustier up high
#include "audio/ambience.hpp"
#include <algorithm>
#include <cmath>
using namespace std;

constexpr double tau = 6.283185307;

void Ambience::birdSong(double time) {
  // A song: 2 to 6 chirps from one bird, from one direction.
  double pan = random(-.8, .8), base = random(2200, 4200), t = time;
  int chirps = 2 + rng() % 5;
  bool rising = rng() % 2;
  for (int i = 0; i < chirps; i++) {
    double length = random(.05, .14), slide = random(.15, .5) * base;
    tones.push_back({t, length, base + (rising ? 0 : slide),
                     base + (rising ? slide : 0), pan, random(.5, 1)});
    t += length + random(.03, .12);
  }
}

void Ambience::owlCall(double time) {
  // "Hoo ... hoo-hoo-hoo": one long note, a pause, three short ones.
  double pan = random(-.9, .9), pitch = random(340, 420), t = time;
  tones.push_back({t, .45, pitch * 1.04, pitch, pan, 1});
  t += .75;
  for (int i = 0; i < 3; i++) {
    tones.push_back({t, .2, pitch, pitch * .97, pan, .8});
    t += .3;
  }
}

void Ambience::sample(double time, double white, double noise, double wind,
                      double out[2]) {
  // Ease each level toward its target over about a second.
  auto ease = [](double &v, double goal) { v += (goal - v) * .00004; };
  ease(now.birds, target.birds);
  ease(now.crickets, target.crickets);
  ease(now.owls, target.owls);
  ease(now.fire, target.fire);
  ease(now.firePan, target.firePan);
  ease(now.height, target.height);

  // Start new songs now and then: more often when there are more birds.
  if (time >= nextBird) {
    if (now.birds > .05)
      birdSong(time);
    nextBird = time + random(1.5, 6) / max(.3, now.birds);
  }
  if (time >= nextOwl) {
    if (now.owls > .2)
      owlCall(time);
    nextOwl = time + random(18, 45);
  }

  double left = 0, right = 0;
  auto add = [&](double a, double pan) {
    left += a * (1 - pan) * .5;
    right += a * (1 + pan) * .5;
  };

  // Tones (birds, owls). The phase of a tone sliding linearly from f0 to
  // f1 over L seconds is 2 pi (f0 t + (f1 - f0) t^2 / 2L); the envelope
  // sin(pi t / L) fades it in and out smoothly.
  for (auto &tone : tones) {
    double t = time - tone.start;
    if (t < 0 || t > tone.length)
      continue;
    double phase =
        tau * (tone.f0 * t + (tone.f1 - tone.f0) * t * t / (2 * tone.length));
    double envelope = sin(M_PI * t / tone.length);
    bool owl = tone.f0 < 1000;
    double level = owl ? .07 * now.owls : .035 * now.birds;
    // An owl's hoo is breathy: mix a little noise into the tone.
    double voice = owl ? sin(phase) * .85 + noise * .3 : sin(phase);
    add(voice * envelope * envelope * level * tone.gain, tone.pan);
  }
  erase_if(tones, [&](auto &t) { return time > t.start + t.length; });

  // Crickets: each one a fixed pitch, chirping in triplets of 25 ms
  // pulses, once every second or so, each at its own tempo.
  if (now.crickets > .01) {
    const double pitch[3] = {4300, 4650, 4100}, rate[3] = {1.1, .87, 1.31},
                 pan[3] = {-.6, .5, .1}, offset[3] = {0, .37, .71};
    for (int k = 0; k < 3; k++) {
      double beat = fmod(time * rate[k] + offset[k], 1.0) / rate[k];
      if (beat >= .15)
        continue; // silent between chirps
      double pulse = fmod(beat, .05);
      if (pulse >= .025)
        continue; // the gap between the three pulses of a chirp
      double envelope = sin(M_PI * pulse / .025);
      add(sin(tau * pitch[k] * time) * envelope * .012 * now.crickets, pan[k]);
    }
  }

  // Fire: a pop starts at random (more often the nearer the fire) and
  // dies away in a few milliseconds; under it, a soft rumble.
  if (now.fire > .01) {
    if (random(0, 1) < now.fire * .00015)
      crackle = random(.4, 1);
    crackle *= .993;
    add((crackle * white * .25 + noise * .035) * now.fire, now.firePan);
  }

  // Wind up high: the mixer already plays wind; add more as you climb,
  // in slow gusts.
  double gust = .5 + .5 * sin(time * .31) * sin(time * .17 + 1);
  add(wind * .25 * now.height * (.4 + gust), 0);

  out[0] += left;
  out[1] += right;
}
