#include "sim/game.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
using namespace std;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
int main() {
  Game g;
  auto &w = g.w;
  auto &p = g.people["Ada"];
  p.creative = true;
  p.x = .5;
  p.y = 20.65;
  p.z = 4.1;
  w.relayYard();
  Cell a{-3, 19, -2}, b{-3, 19, 0}, gate{0, 19, -1}, lamp{3, 19, -1};
  auto act = [&](Cell q, Action action) {
    double x = q[0] + .5 - p.x, z = q[2] + .5 - p.z;
    p.in = {0, atan2(x, -z), atan2(q[1] + .55 - p.y - 1.6, hypot(x, z)), action,
            1};
    p.step(w, g.people);
  };
  CHECK(w.machines.at(lamp).active);
  act(a, Action::WireUse);
  w.runFactory(60);
  CHECK(!w.machines.at(lamp).active);
  act(gate, Action::WireRotate);
  w.runFactory(120);
  CHECK(w.machines.at(lamp).active);
  act(gate, Action::WireDisconnect);
  w.runFactory(180);
  CHECK(!w.machines.at(lamp).active);
  act(b, Action::WireConnect);
  CHECK(p.lead == b);
  act(gate, Action::WireConnect);
  CHECK(p.lead == noPin);
  w.runFactory(240);
  CHECK(w.machines.at(lamp).active);
  act(gate, Action::WireConnect);
  act(gate, Action::WireConnect);
  CHECK(p.feedback == 6 || p.feedback == 9);
  act(gate, Action::WireCancel);
  act(lamp, Action::WireDisconnect);
  w.runFactory(300);
  CHECK(!w.machines.at(lamp).active);
  act(gate, Action::WireConnect);
  act(lamp, Action::WireConnect);
  w.runFactory(360);
  CHECK(w.machines.at(lamp).active);
  double dx = .14 - p.x, dz = p.z + .78;
  p.in = {0, atan2(dx, dz), atan2(20.045 - p.y - 1.6, hypot(dx, dz)),
          Action::WireDisconnect, 1};
  p.step(w, g.people);
  CHECK(w.machines.at(gate).sources == vector<Cell>{b});
  CHECK(w.machines.at(gate).pin(0) == 1);
  auto path =
      (filesystem::temp_directory_path() /
       ("ashwire-" +
        to_string(chrono::steady_clock::now().time_since_epoch().count()) +
        ".db"))
          .string();
  {
    Store db(path, g, 73);
    db.save(g);
  }
  {
    Game again;
    Store db(path, again, 42);
    CHECK(again.w.rivers && again.w.machines == w.machines);
    again.w.put(b, Air);
    again.w.runFactory(420);
    CHECK(!again.w.machines.at(lamp).active);
  }
  filesystem::remove(path);
  World home;
  Player guest;
  guest.x = .5;
  guest.z = .5;
  guest.y = 19;
  home.put({0, 19, -2}, Door);
  home.put({0, 20, -2}, Door);
  guest.in = {0, 0, 0, Action::Use, 1};
  guest.step(home, {});
  CHECK(home.machines.at({0, 19, -2}).charge &&
        home.machines.at({0, 20, -2}).charge);
  guest.z = -1.5;
  CHECK(!guest.blocked(home));
  guest.z = .5;
  guest.in.action = Action::Use;
  guest.step(home, {});
  guest.z = -1.5;
  CHECK(guest.blocked(home));
  home.put({2, 19, -2}, Bench);
  guest.energy = 1;
  guest.operateMachine(home, {2, 19, -2}, Action::Use);
  CHECK(guest.energy == 100);
  World wet;
  Player swimmer;
  swimmer.x = 27;
  swimmer.y = 18;
  swimmer.z = .5;
  for (int i = 0; i < 150; i++)
    swimmer.step(wet, {});
  CHECK(wet.swimming(swimmer.x, swimmer.y, swimmer.z) &&
        abs(swimmer.y - 15.7) < .1 && swimmer.health == 100);
  CHECK(rainfall(0) == 0 && rainfall(9100) == 1);
  cout << "Wiring, saved signals and water passed\n";
}
