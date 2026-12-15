#pragma once
#include "world.hpp"
#include <cstdint>
#include <iomanip>
#include <sqlite3.h>
#include <sstream>
struct Game {
  World w;
  map<string, Player> people;
  int clock = 0;
};
string state(const string &id, const Player &p);
bool readState(istream &s, string &id, Player &p);
class Store {
  sqlite3 *db = nullptr;
  void sql(string query);

public:
  Store(string file, Game &g, int seed);
  ~Store() { sqlite3_close(db); }
  Player load(string id);
  void save(Game &g);
};
struct Link {
  intptr_t fd = -1;
  string input, output, id;
  bool pump();
  bool line(string &out);
  void closeLink();
};
intptr_t listenLocal(int port);
intptr_t acceptPeer(intptr_t fd);
intptr_t dial(string host, int port);
string machineState(Cell p, const Machine &m);
bool readMachine(istream &s, World &w);
string wildlifeState(const World &w);
bool readWildlife(istream &s, World &w);
