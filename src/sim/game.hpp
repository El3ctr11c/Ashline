#pragma once
#include "sim/player.hpp"
#include <cstdint>
#include <iomanip>
#include <sqlite3.h>
#include <sstream>
struct Game {
  World w;
  std::map<std::string, Player> people;
  int clock = 0;
  // Once per tick: how fast has each player moved? Fast movers scare
  // animals off (World::threats). Uses only positions, which every
  // client knows, so all of them see the animals in the same places.
  void watchPlayers();
  // After every player's tick: put each player aboard an airship back on
  // its deck, wherever the pilot took the ship this tick (flight.cpp).
  void carryCrew();
  std::map<std::string, Threat> alarm; // per player, fades when still
  std::map<std::string, Point> lastSeen;
};
std::string state(const std::string &id, const Player &p);
bool readState(std::istream &s, std::string &id, Player &p);
class Store {
  sqlite3 *db = nullptr;
  void sql(std::string query);
  bool solo;
  Point spawn{.5, 19, .5}; // where load() puts players new to this world

public:
  Store(std::string file, Game &g, int seed, bool solo = false);
  ~Store() { sqlite3_close(db); }
  Player load(std::string id);
  void save(Game &g);
  // Writes a copy of this world to `file` as a custom map: the seed,
  // terrain and everything built, but no characters. Players of the map
  // start at `spawn`. Save first so the copy is up to date.
  void exportMap(const std::string &file, Point spawn);
};
struct Link {
  intptr_t fd = -1;
  std::string input, output, id;
  bool pump();
  bool line(std::string &out);
  void closeLink();
};
intptr_t listenLocal(int port);
intptr_t acceptPeer(intptr_t fd);
intptr_t dial(std::string host, int port);
std::string machineState(Cell p, const Machine &m);
bool readMachine(std::istream &s, World &w);
std::string wildlifeState(const World &w);
bool readWildlife(std::istream &s, World &w);
