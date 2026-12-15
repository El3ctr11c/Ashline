#pragma once
#include "game.hpp"
#include <SDL3/SDL.h>
#include <random>
class Effects {
  struct Voice {
    int type;
    float pan, gain;
    int frame = 0;
  };
  vector<Voice> voices;
  map<string, int> last;
  SDL_AudioStream *stream = nullptr;
  mt19937 rng{1701};
  int lastBurst = -1;
  int lastStorm = -1;
  double time = 0, wind = 0, noise = 0, px = 0, pz = 0, stride = 0;
  bool started = false, muted = false;

float volume = 1.f;
public:
  void gain(float level){volume=level;if(stream) SDL_SetAudioStreamGain(stream,muted?0:volume);}
  Effects();
  void toggle();
  void close();
  ~Effects() { close(); }
  void cue(int type, float pan = 0, float gain = 1);
  void update(Game &g, string id);
};
