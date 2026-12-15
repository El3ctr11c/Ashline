#pragma once
#include "worlds.hpp"
#include <SDL3/SDL.h>
struct Options {
  int music = 35, effects = 100, sensitivity = 100;
  bool low = false, fullscreen = false;
  void load();
  void save() const;
};
struct Frontend {
  enum Page { Home, Create, Library, Scenarios, Settings };
  Page page = Home;
  Options options;
  int row = 0, offset = 0, activeSeed = 0;
  bool playing = false, closed = false, quit = false, creative = false,
       creating = false, replace = true;
  std::string seed = std::to_string(rollSeed()), choice, message;
  std::vector<SavedWorld> saves;
  void open(Page p);
  int count() const;
  void event(SDL_Event &e, SDL_Window *win);
  void draw(int width, int height) const;
};
void setWeather(bool low);
