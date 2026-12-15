#pragma once
// ===========================================================================
//  ambience.hpp  —  background sounds of the world, made from sine waves
// ===========================================================================
//  Birdsong by day, crickets and the odd owl at night, campfire crackle,
//  and wind that grows with height. Nothing is recorded: every sound is
//  built sample by sample from sine waves and noise (see ambience.cpp).
//
//  Effects (effects.cpp) owns one Ambience. Once per frame it says how
//  much of each layer the scene calls for (set); then, for every audio
//  sample, it asks for the next stereo value (sample).
#include <random>
#include <vector>

class Ambience {
public:
  // How loud each layer should be now, 0 to 1. `fire` also sets where the
  // fire is: firePan -1 (left) to 1 (right).
  struct Levels {
    double birds = 0, crickets = 0, owls = 0, fire = 0, firePan = 0, height = 0;
  };
  void set(const Levels &l) { target = l; }
  // Adds this sample's ambience to out[0] (left) and out[1] (right).
  // `time` is in seconds; white, noise and wind are the mixer's shared
  // noise sources (white noise, and two smoothed versions of it).
  void sample(double time, double white, double noise, double wind,
              double out[2]);

private:
  // One pitched sound: a sine wave sliding from f0 to f1 Hz, faded in and
  // out over `length` seconds.
  struct Tone {
    double start, length, f0, f1, pan, gain;
  };
  std::vector<Tone> tones;
  Levels target, now; // `now` eases toward `target` so nothing clicks
  double nextBird = 2, nextOwl = 20, crackle = 0;
  std::mt19937 rng{404};
  double random(double lo, double hi) {
    return std::uniform_real_distribution<double>(lo, hi)(rng);
  }
  void birdSong(double time);
  void owlCall(double time);
};
