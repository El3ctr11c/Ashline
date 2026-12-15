#include "audio/music.hpp"
#include <algorithm>
#include <iostream>
using namespace std;
namespace fs = std::filesystem;
Music::Music() {
  std::error_code ec;
  fs::path base = SDL_GetBasePath() ? SDL_GetBasePath() : ".";
  for (auto path :
       {fs::path("music"), base / "music", base.parent_path() / "music",
        base.parent_path().parent_path() / "music"}) {
    if (!fs::is_directory(path, ec))
      continue;
    for (auto it = fs::directory_iterator(path, ec);
         !ec && it != fs::directory_iterator(); it.increment(ec)) {
      if (!it->is_regular_file(ec))
        continue;
      auto ext = it->path().extension().string();
      for (auto &c : ext)
        c = std::tolower((unsigned char)c);
      if (ext == ".wav" || ext == ".mp3" || ext == ".ogg" || ext == ".flac")
        tracks.push_back(it->path());
    }
    break;
  }
  std::sort(tracks.begin(), tracks.end());
  if (!tracks.empty() && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    std::cerr << SDL_GetError() << "\n";
    tracks.clear();
  }
}
void Music::skip() {
  if (file)
    sf_close(file);
  if (stream)
    SDL_DestroyAudioStream(stream);
  file = nullptr;
  stream = nullptr;
}
void Music::toggle() {
  muted = !muted;
  if (stream)
    SDL_SetAudioStreamGain(stream, muted ? 0 : volume);
}
void Music::update() {
  if (tracks.empty())
    return;
  if (!stream) {
    auto path = tracks[next];
    next = (next + 1) % tracks.size();
    SF_INFO info{};
    file = sf_open(path.string().c_str(), SFM_READ, &info);
    if (!file || info.channels < 1 || info.channels > 2 || info.frames < 1) {
      std::cerr << "Skipping unreadable or unsupported track " << path << "\n";
      skip();
      std::erase(tracks, path);
      next = 0;
      return;
    }
    channels = info.channels;
    SDL_AudioSpec spec{SDL_AUDIO_F32, static_cast<Uint8>(channels),
                       info.samplerate};
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                       nullptr, nullptr);
    if (!stream || !SDL_ResumeAudioStreamDevice(stream)) {
      std::cerr << "Audio unavailable " << SDL_GetError() << "\n";
      skip();
      tracks.clear();
      return;
    }
    SDL_SetAudioStreamGain(stream, muted ? 0 : volume);
    std::clog << "Playing " << path << "\n";
  }
  if (!file) {
    if (SDL_GetAudioStreamAvailable(stream) <= 0)
      skip();
    return;
  }
  for (int chunk = 0;
       chunk < 4 && file && SDL_GetAudioStreamQueued(stream) < 131072;
       chunk++) {
    float data[8192];
    auto frames = sf_readf_float(file, data, 4096);
    if (frames > 0)
      SDL_PutAudioStreamData(stream, data,
                             int(frames * channels * sizeof(float)));
    else {
      if (tracks.size() == 1 && sf_seek(file, 0, SEEK_SET) == 0)
        continue;
      sf_close(file);
      file = nullptr;
      SDL_FlushAudioStream(stream);
    }
  }
}
