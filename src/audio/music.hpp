#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <sndfile.h>
#include <vector>
class Music {
  std::vector<std::filesystem::path> tracks;
  size_t next = 0;
  SNDFILE *file = nullptr;
  SDL_AudioStream *stream = nullptr;
  int channels = 0;
  bool muted = false;

  float volume = .35f;

public:
  void gain(float level) {
    volume = level;
    if (stream)
      SDL_SetAudioStreamGain(stream, muted ? 0 : volume);
  }
  Music();
  Music(const Music &) = delete;
  ~Music() { skip(); }
  void update();
  void toggle();
  void skip();
};
