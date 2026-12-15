#include "game.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
#include "flight.hpp"
int main() {
  Game g;
  auto &w = g.w;
  auto file =
      filesystem::temp_directory_path() /
      ("ashflight" +
       to_string(chrono::steady_clock::now().time_since_epoch().count()) +
       ".db");
  {
    Store db(file.string(), g, 73);
    auto &p = g.people["Ada"];
    p = db.load("Ada");
    auto &q = g.people["Bo"];
    q = db.load("Bo");
    auto step = [&](Player &pilot, int action, int keys = 0) {
      pilot.in.action = action;
      pilot.in.keys = keys;
      pilot.step(w, g.people);
    };
    auto initial = w.ships;
    step(p, 26);
    CHECK(p.helm == 0);
    step(q, 26);
    CHECK(q.helm == -1);
    step(p, 0, 1 | 8 | 16);
    CHECK(w.ships[0].x > initial[0].x && w.ships[0].yaw > initial[0].yaw &&
          w.ships[0].y > initial[0].y);
    CHECK(w.ships[1] == initial[1]);
    auto parked = w.ships;
    step(p, 27);
    CHECK(w.flights.empty());
    w.raids = true;
    step(q, 27);
    CHECK(w.flights.empty());
    step(p, 27);
    CHECK(w.flights.size() == 1);
    step(p, 27);
    CHECK(w.flights.size() == 1);
    w.advance(165);
    CHECK(w.bursts.size() == 1);
    step(p, 26);
    CHECK(p.helm == -1 && !p.blocked(w));
    step(q, 26);
    CHECK(q.helm == 0);
    g.people.erase("Bo");
    w.advance(2865);
    CHECK(w.ships == parked && w.bursts.empty());
    p.x = 190;
    step(p, 26);
    CHECK(p.helm == -1);
    db.save(g);
  }
  Game reloaded;
  {
    Store db(file.string(), reloaded, 73);
    CHECK(reloaded.w.ships == w.ships);
  }
  filesystem::remove(file);
  Game lab;
  auto &pilot = lab.people["Test"];
  pilot.y = 19;
  pilot.in.action = 26;
  pilot.step(lab.w, lab.people);
  CHECK(pilot.helm == 0);
  pilot.in.pitch = -1.49;
  pilot.in.action = 1;
  pilot.step(lab.w, lab.people);
  CHECK(lab.w.flights.empty());
  pilot.creative = true;
  pilot.in.action = 1;
  pilot.step(lab.w, lab.people);
  CHECK(lab.w.flights.size() == 1 && lab.w.flights.front().kind == 28);
  auto end = lab.w.flights.front().end;
  lab.w.advance(36);
  CHECK(lab.w.get(end) == Air);
}
