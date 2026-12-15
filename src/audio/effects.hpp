#pragma once
#include "audio/ambience.hpp"
#include "sim/game.hpp"
#include <SDL3/SDL.h>
#include <random>
class Effects {
  struct Voice {
    Cue type;
    float pan, gain;
    int frame = 0;
    float pitch = 1; // animal calls: young ones are higher
  };
  double nextCall = 0; // time of the next check for animal calls
  std::vector<Voice> voices;
  std::map<std::string, int> last;
  SDL_AudioStream *stream = nullptr;
  std::mt19937 rng{1701};
  int lastBurst = -1;
  std::array<bool, 2> afloat{};  // which airships were built last update
  std::map<Cell, int> hurtHeard; // animal wounds already cried out for
  int lastStorm = -1;
  double time = 0, wind = 0, noise = 0, px = 0, pz = 0, stride = 0;
  bool started = false, muted = false;

  float volume = 1.f;
  Ambience ambience; // birds, crickets, owls, fire crackle, high wind

public:
  void gain(float level) {
    volume = level;
    if (stream)
      SDL_SetAudioStreamGain(stream, muted ? 0 : volume);
  }
  Effects();
  void toggle();
  void close();
  ~Effects() { close(); }
  void cue(Cue type, float pan = 0, float gain = 1, float pitch = 1);
  void update(Game &g, std::string id);
};
