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
using namespace std;
int main() {
  Game g;
  auto &w = g.w;
  auto file =
      filesystem::temp_directory_path() /
      ("ashflight" +
       to_string(chrono::steady_clock::now().time_since_epoch().count()) +
       ".db");
  {
    // New worlds have no airships until a shipyard builds one.
    auto fresh = filesystem::temp_directory_path() / "ashflight-new.db";
    filesystem::remove(fresh);
    Game made;
    {
      Store db(fresh.string(), made, 73);
      CHECK(made.w.richTerrain && !made.w.ships[0].built &&
            !made.w.ships[1].built);
      CHECK(made.w.launchAirship({0, 44, 0}) && made.w.ships[0].built &&
            !made.w.ships[1].built);
      db.save(made);
    }
    Game reloaded;
    {
      Store db(fresh.string(), reloaded, 73);
      CHECK(reloaded.w.ships[0].built && !reloaded.w.ships[1].built);
    }
    filesystem::remove(fresh);
  }
  {
    // The rest uses a classic (version 4) save, where both ships exist.
    sqlite3 *raw;
    sqlite3_open(file.string().c_str(), &raw);
    sqlite3_exec(raw,
                 "CREATE TABLE terrain_version(v INTEGER);"
                 "INSERT INTO terrain_version VALUES(4)",
                 nullptr, nullptr, nullptr);
    sqlite3_close(raw);
    Store db(file.string(), g, 73);
    auto &p = g.people["Ada"];
    p = db.load("Ada");
    auto &q = g.people["Bo"];
    q = db.load("Bo");
    auto step = [&](Player &pilot, Action action, int keys = 0) {
      pilot.in.action = action;
      pilot.in.keys = keys;
      pilot.step(w, g.people);
    };
    auto initial = w.ships;
    step(p, Action::Helm);
    CHECK(p.helm == 0);
    step(q, Action::Helm);
    CHECK(q.helm == -1);
    step(p, Action::None, Move::Forward | Move::Right | Move::Up);
    CHECK(w.ships[0].x > initial[0].x && w.ships[0].yaw > initial[0].yaw &&
          w.ships[0].y > initial[0].y);
    CHECK(w.ships[1] == initial[1]);
    auto parked = w.ships;
    step(p, Action::DropBomb);
    CHECK(w.flights.empty());
    w.raids = true;
    step(q, Action::DropBomb);
    CHECK(w.flights.empty());
    step(p, Action::DropBomb);
    CHECK(w.flights.size() == 1);
    step(p, Action::DropBomb);
    CHECK(w.flights.size() == 1);
    w.advance(165);
    CHECK(w.bursts.size() == 1);
    step(p, Action::Helm);
    CHECK(p.helm == -1 && !p.blocked(w));
    step(q, Action::Helm);
    CHECK(q.helm == 0);
    g.people.erase("Bo");
    w.advance(2865);
    CHECK(w.ships == parked && w.bursts.empty());
    p.x = 190;
    step(p, Action::Helm);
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
  pilot.in.action = Action::Helm;
  pilot.step(lab.w, lab.people);
  CHECK(pilot.helm == 0);
  pilot.in.pitch = -1.49;
  pilot.in.action = Action::Primary;
  pilot.step(lab.w, lab.people);
  CHECK(lab.w.flights.empty());
  pilot.creative = true;
  pilot.in.action = Action::Primary;
  pilot.step(lab.w, lab.people);
  CHECK(lab.w.flights.size() == 1 &&
        lab.w.flights.front().kind == Projectile::FluxCannon);
  auto end = lab.w.flights.front().end;
  lab.w.advance(36);
  CHECK(lab.w.get(end) == Air);
}
