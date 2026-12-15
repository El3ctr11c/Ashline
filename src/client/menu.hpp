#pragma once
#include "save/worlds.hpp"
#include <SDL3/SDL.h>
// ===========================================================================
//  menu.hpp  —  the title menu and the in-game pause menu
// ===========================================================================
// Player preferences, kept in ashline.cfg.
struct Options {
  int music = 35, effects = 100, sensitivity = 100;
  int creativeSpeed = 100;
  int pixels = 3; // retro look: screen pixels per scene pixel, 1 = off
  bool low = false, fullscreen = false;
  void load();
  void save() const;
  bool operator==(const Options &) const = default;
};
// The menu panel. client.cpp feeds it SDL events and reads back what the
// player chose: `choice` (a save file or preset flag) on the title menu, or
// `closed` / `toTitle` / `quit` from the pause menu.
struct Frontend {
  enum Page { Home, Create, Library, Scenarios, Settings, Paused, Maps };
  Page page = Home;
  Options options;
  int row = 0, offset = 0, activeSeed = 0;
  bool draggingSpeed = false;
  int rowHeight() const { return page == Settings ? 37 : 42; }
  bool playing = false; // true: this is the pause menu of a running game
  bool solo = false, night = false, toggleDaylight = false;
  bool closed = false;    // pause menu: resume the game
  bool toTitle = false;   // pause menu: save and go back to the title menu
  bool quit = false;      // close the program (after saving)
  bool exportMap = false; // pause menu: save this world as a custom map
  bool creative = false, creating = false, replace = true;
  std::string seed = std::to_string(rollSeed()), choice, message;
  std::vector<SavedWorld> saves; // My Worlds or Custom Maps, as listed
  // My Worlds and Custom Maps share one list layout.
  bool listing() const { return page == Library || page == Maps; }
  int confirmDelete = -1; // My Worlds: the save asking "delete?", or -1
  void open(Page p);
  int count() const;
  void event(SDL_Event &e, SDL_Window *win);
  void draw(int width, int height) const;
};
void setWeather(bool low);
