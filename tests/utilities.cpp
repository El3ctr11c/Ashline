#include "sim/game.hpp"
#include <iostream>
using namespace std;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
int main() {
  Game game;
  auto &w = game.w;
  auto &p = game.people["test"];
  p.y = 19;
  w.allowCreative = false;
  p.in.action = Action::ToggleCreative;
  p.step(w, game.people);
  CHECK(!p.creative);
  p.in.pitch = -1.5;
  p.in.action = Action::FireBlastOrb;
  p.step(w, game.people);
  CHECK(w.edits.empty());
  w.allowCreative = true;
  p.in = {Move::Up, 0, 0, Action::ToggleCreative, 1};
  auto before = p.water;
  p.step(w, game.people);
  CHECK(p.creative && p.water == before && p.y > 19);
  p.in = {0, 0, -.66, Action::Place, Solar};
  p.step(w, game.people);
  CHECK(w.machines.size() == 1 && p.bag[Plate] == 0);
  auto editsBefore = w.pendingEdits.size();
  p.in.action = Action::FireBlastOrb;
  p.step(w, game.people);
  CHECK(w.machines.size() == 1 && w.pendingEdits.size() == editsBefore &&
        !w.impacts.empty() && w.get({0, 0, 0}) == Rock);
  {
    Store db(":memory:", game, 73);
    db.save(game);
    CHECK(db.load("test").creative);
  }
  Cell a{15, 44, 0}, b{16, 44, 0}, c{17, 44, 0}, d{16, 44, 1};
  w.put(a, Solar);
  w.put(b, Switch);
  w.put(c, Battery);
  w.runFactory(0);
  CHECK(w.machines[c].charge == 0);
  p.operateMachine(w, b, Action::Use);
  w.runFactory(60);
  CHECK(w.machines[c].charge == 10);
  w.toggleDaylight(120);
  CHECK(w.isNight(120) && w.sunTime(120) == dayTicks / 2);
  w.runFactory(120);
  CHECK(w.machines[c].charge == 10);
  w.toggleDaylight(120);
  CHECK(!w.isNight(120) && w.sunTime(121) == 1);
  w.runFactory(36000);
  CHECK(w.machines[c].charge == 10);
  w.put({15, 45, 0}, Rock);
  w.runFactory(120);
  CHECK(w.machines[c].charge == 10);
  w.put({15, 45, 0}, Air);
  w.put(a, Wind);
  w.put(b, Logic);
  w.put(d, Sequencer);
  p.operateMachine(w, d, Action::Use);
  w.runFactory(240);
  CHECK(w.machines[b].active && w.machines[c].charge > 10);
  w.runFactory(300);
  CHECK(!w.machines[b].active);
  p.operateMachine(w, b, Action::Rotate);
  p.operateMachine(w, b, Action::Rotate);
  w.runFactory(360);
  CHECK(w.machines[b].active);
  w.put(a, Pump);
  w.put(b, Pipe);
  w.put(c, Tank);
  for (int tick = 0; tick < 1800; tick += 60)
    w.runFactory(tick);
  CHECK(w.machines[c].charge == 24);
  w.put(b, Air);
  p.flask = 0;
  p.operateMachine(w, c, Action::Use);
  w.runFactory(60);
  CHECK(p.flask == 3 && w.machines[c].charge == 21);
  w.put(a, Rock);
  w.put({15, 45, 0}, Plank);
  w.put({16, 45, 0}, Slab);
  w.checkSupport({14, 45, 0});
  CHECK(w.get({16, 45, 0}) == Slab);
  w.put(a, Air);
  w.checkSupport(a);
  CHECK(!w.get({16, 45, 0}));
  w.put(a, Ramp);
  Player test;
  test.x = 15.5;
  test.z = .5;
  test.y = 44.6;
  CHECK(!test.blocked(w));
  test.y = 44.4;
  CHECK(test.blocked(w));
  cout << "Creative mode, arcade effects, utilities and construction passed\n";
}
