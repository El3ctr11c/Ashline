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
    auto it = find_if(animals.begin(), animals.end(),
                      [](auto &a) { return a.id == Cell{0, 0, 0}; });
    CHECK(it != animals.end());
    p.x = it->feet[0] - 1.44;
    p.z = it->feet[2] + 1.08;
    p.y = it->feet[1];
    p.in.yaw = atan2(1.44, 1.08);
    p.in.pitch = atan2(-.77, 1.8);
    p.fieldAction(w, Action::Knife);
    CHECK(w.fallen.empty()); // Tree blocks this approach.
    p.x = it->feet[0] + 1.44;
    p.in.yaw = -p.in.yaw;
    p.fieldAction(w, Action::Knife);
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
