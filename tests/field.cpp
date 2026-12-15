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
  auto &p = g.people["Ada"];
  auto path =
      filesystem::temp_directory_path() /
      ("ashfield" +
       to_string(chrono::steady_clock::now().time_since_epoch().count()) +
       ".db");
  {
    Store db(path.string(), g, 73);
    auto animals = w.wildlife(9, -4, 0);
    auto it = find_if(animals.begin(), animals.end(), [](auto &a) {
      return a.species() == Species::Deer && !a.dead;
    });
    CHECK(it != animals.end());
    // A player who has not moved does not scare animals.
    g.watchPlayers();
    CHECK(w.threats.empty());
    // Approach from each side in turn: a wall in the way stops the knife;
    // once it is gone the knife reaches the deer (unless a tree is in the
    // way from that side, so try another).
    for (int side = 0; side < 8 && w.fallen.empty(); side++) {
      double a = side * .785398, dx = 1.8 * cos(a), dz = 1.8 * sin(a);
      p.x = it->feet[0] + dx;
      p.z = it->feet[2] + dz;
      p.y = it->feet[1];
      p.in.yaw = atan2(-dx, dz);
      p.in.pitch = atan2(-.77, 1.8);
      Cell wall{int(floor(it->feet[0] + dx / 2)), int(floor(p.y + 1.2)),
                int(floor(it->feet[2] + dz / 2))};
      if (w.get(wall))
        continue;
      w.put(wall, Brick);
      p.toolDelay = 0;
      p.fieldAction(w, Action::Knife);
      CHECK(w.fallen.empty());
      w.put(wall, Air);
      p.toolDelay = 0;
      p.fieldAction(w, Action::Knife);
    }
    CHECK(w.fallen.size() == 1);
    p.toolDelay = 0;
    p.in.pitch = atan2(-1.41, 1.8);
    p.fieldAction(w, Action::Knife);
    CHECK(p.meat == 3);
    p.toolDelay = 0;
    p.fieldAction(w, Action::Knife);
    CHECK(p.meat == 3);
    p.bag[Log] = 1;
    p.fieldAction(w, Action::Cook);
    CHECK(p.meat == 2 && p.meals == 1 && p.bag[Log] == 0);
    db.save(g);
    {
      // Stand near a deer, then walk at it: it backs off, but never faster
      // than a deer can run (12 m/s = 0.2 m a tick).
      Game walk;
      walk.w.seed = w.seed;
      walk.w.rivers = w.rivers;
      auto &hunter = walk.people["Hunter"];
      auto herd = walk.w.wildlife(0, 0, 100);
      auto deer = find_if(herd.begin(), herd.end(), [](auto &a) {
        return a.species() == Species::Deer && !a.dead;
      });
      CHECK(deer != herd.end());
      Cell id = deer->id;
      hunter.x = deer->feet[0] - 4; // standing close, then walking on
      walk.watchPlayers();
      hunter.z = deer->feet[2];
      Point last = deer->feet;
      double furthest = 0;
      for (int tick = 100; tick < 220; tick++) { // walks right through
        hunter.x += 4.7 / TicksPerSecond;        // walking pace
        walk.watchPlayers();
        for (auto &a : walk.w.wildlife(hunter.x, hunter.z, tick))
          if (a.id == id) {
            furthest =
                max(furthest, hypot(a.feet[0] - last[0], a.feet[2] - last[2]));
            last = a.feet;
          }
      }
      CHECK(furthest < .2);
      CHECK(!walk.w.threats.empty());
    }
  }
  {
    Game again;
    Store db(path.string(), again, 73);
    auto q = db.load("Ada");
    CHECK(q.meat == 2 && q.meals == 1 && again.w.fallen.size() == 1);
    q.food = 10;
    q.fieldAction(again.w, Action::EatMeal);
    CHECK(q.food == 58 && q.meals == 0);
    again.w.advance(10800);
    CHECK(again.w.fallen.empty());
  }
  filesystem::remove(path);
  p.x = p.z = .5;
  p.y = 21;
  p.in.pitch = -1.54;
  p.fieldAction(w, Action::CometRocket);
  CHECK(w.flights.empty());
  p.creative = true;
  p.fieldAction(w, Action::CometRocket);
  CHECK(w.flights.size() == 1);
  auto end = w.flights.front().end;
  w.advance(35);
  CHECK(w.get(end) != Air);
  w.advance(36);
  CHECK(w.get(end) == Air && w.flights.empty());
  auto parked = w.ships;
  w.raids = true;
  w.advance(2865);
  CHECK(w.bursts.empty() && w.ships == parked);
  CHECK(age(15, 71990) == 25);
}
