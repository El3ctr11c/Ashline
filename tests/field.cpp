#include "sim/game.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
#include "sim/flight.hpp"
using namespace std;
static void wardens() {
  auto path =
      filesystem::temp_directory_path() /
      ("ashwarden" +
       to_string(chrono::steady_clock::now().time_since_epoch().count()) +
       ".db");
  Cell home{-58, 18, 2385};
  {
    Game g;
    Store db(path.string(), g, 105, true);
    auto &p = g.people["Scout"];
    auto &w = g.w;
    p.x = -57.5;
    p.y = 18;
    p.z = 2392;
    p.creative = true;
    for (int i = 2384; i <= 2392; i++) {
      w.put({-58, 17, i}, Asphalt);
      for (int y : {18, 19, 20})
        w.put({-58, y, i}, Air);
    }
    p.updateWalkers(w);
    CHECK(w.walkers.contains(home));
    auto &r = w.walkers.at(home);
    CHECK(r.z != 2385.5 && !r.lock);
    r.direction = 1;
    p.creative = false;
    w.time = 1;
    w.put({-58, 20, 2388}, Concrete);
    w.put({-58, 19, 2388}, Concrete);
    for (int i = 0; i < 95; i++)
      p.updateWalkers(w);
    CHECK(!r.lock && p.health == 100 && !p.findWalker(w, 18));
    w.put({-58, 20, 2388}, Air);
    w.put({-58, 19, 2388}, Air);
    double initial = r.z;
    for (int i = 0; i < 89; i++)
      p.updateWalkers(w);
    CHECK(r.alert && r.lock && r.z > initial + 2 && p.health == 100);
    p.updateWalkers(w);
    CHECK(r.beam && p.health == 92);
    p.fieldShot(w, 20, 12, 1);
    CHECK(r.hp == 228);
    for (int i = 0; i < 18; i++)
      p.fieldShot(w, 20, 12, 1);
    CHECK(r.hp == 12);
    p.fieldShot(w, 20, 12, 1);
    CHECK(!r.hp && !p.findWalker(w, 18));
    g.clock = w.time;
    db.save(g);
  }
  {
    Game g;
    Store db(path.string(), g, 105, true);
    auto &p = g.people["Scout"];
    auto &r = g.w.walkers.at(home);
    CHECK(!r.hp && !r.salvaged);
    p.x = -57.5;
    p.y = 18;
    p.z = r.z + 2;
    p.in.pitch = -.58;
    p.in.action = Action::Use;
    p.step(g.w, g.people);
    p.in.action = Action::Use;
    p.step(g.w, g.people);
    CHECK(r.salvaged && p.bag[Scrap] == 3 && p.bag[Electronics] == 1);
    db.save(g);
  }
  {
    Game g;
    Store db(path.string(), g, 105, true);
    auto p = db.load("Scout");
    CHECK(g.w.walkers.at(home).salvaged && p.bag[Electronics] == 1);
    g.w.time = 180 * TicksPerSecond + 1;
    p.updateWalkers(g.w);
    CHECK(!g.w.walkers.contains(home));
  }
  filesystem::remove(path);
}
int main() {
  wardens();
  Game g;
  auto &w = g.w;
  auto &p = g.people["Ada"];
  auto path =
      filesystem::temp_directory_path() /
      ("ashfield" +
       to_string(chrono::steady_clock::now().time_since_epoch().count()) +
       ".db");
  {
    Store db(path.string(), g, 73, true);
    // These checks shoot down at a deer from 9 m up, which the taller
    // pines of terrain 9 would be in the way of: use the older trees.
    w.tallPines = false;
    auto animals = w.wildlife(9, -4, 0);
    auto it = find_if(animals.begin(), animals.end(), [](auto &a) {
      return a.species() == Species::Deer && !a.dead;
    });
    CHECK(it != animals.end());
    // A player who has not moved does not scare animals.
    g.watchPlayers();
    CHECK(w.threats.empty());
    CHECK(validAction(int(primaryAction(Tool::Rifle))));
    // The hunting checks below use a fully equipped Survival character.
    for (Tool t : {Tool::Spear, Tool::Knife, Tool::Rifle})
      p.tools |= 1u << int(t);
    // Look down from beyond knife reach, first through a solid block.
    p.x = it->feet[0];
    p.z = it->feet[2];
    p.y = it->feet[1] + 9;
    p.in.pitch = -1.57;
    Cell cover{int(floor(p.x)), int(floor(p.y - 2)), int(floor(p.z))};
    int old = w.get(cover);
    Cell adjacent{cover[0] + 1, cover[1], cover[2]};
    int original = w.get(adjacent);
    w.put(adjacent, Brick);
    w.put(cover, Brick);
    p.fieldAction(w, Action::Rifle);
    CHECK(w.fallen.empty() && p.toolDelay == 72 && p.fx == Cue::RifleImpact);
    CHECK(p.impact == cover && w.get(cover) == Brick &&
          w.get(adjacent) == Brick);
    CHECK(w.impacts.size() == 1 && w.impacts.back().cell == cover);
    CHECK(abs(w.impacts.back().point[1] - cover[1] - 1) < .001);
    CHECK(w.impacts.back().normal[1] == 1);
    w.put(adjacent, original);
    w.put(cover, old);
    CHECK(w.impacts.empty());
    p.fieldAction(w, Action::Rifle);
    CHECK(w.fallen.empty());
    p.toolDelay = 0;
    p.fieldAction(w, Action::Rifle);
    CHECK(w.fallen.contains(it->id) && p.meat == 0);
    p.toolDelay = 0;
    p.fieldAction(w, Action::Rifle);
    CHECK(!w.fallen.at(it->id).taken && p.meat == 0);
    w.fallen.clear();
    CHECK(primaryAction(Tool::Spear) == Action::Spear);
    CHECK(validAction(int(Action::Spear)));
    p.toolDelay = 0;
    p.fieldAction(w, Action::Spear);
    CHECK(w.fallen.empty() && p.fx == Cue::Spear);
    p.y = it->feet[1] + 3.5;
    Cell barrier{cover[0], int(floor(p.y)), cover[2]};
    int prior = w.get(barrier);
    w.put(barrier, Brick);
    p.toolDelay = 0;
    p.fieldAction(w, Action::Spear);
    CHECK(w.get(barrier) == Brick && w.fallen.empty());
    w.put(barrier, prior);
    p.fieldAction(w, Action::Spear);
    CHECK(w.fallen.empty() && p.toolDelay == 36);
    p.toolDelay = 0;
    p.fieldAction(w, Action::Spear);
    CHECK(w.fallen.contains(it->id) && p.meat == 0);
    w.fallen.clear();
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
    w.toggleDaylight(g.clock);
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
    Store db(path.string(), again, 73, true);
    CHECK(again.clock == g.clock &&
          again.w.sunTime(again.clock) == dayTicks / 2);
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
  CHECK(w.get(end) != Air && w.flights.empty());
  CHECK(!w.impacts.empty() && w.impacts.back().cell == end);
  auto parked = w.ships;
  w.raids = true;
  w.advance(2865);
  CHECK(w.bursts.empty() && w.ships == parked);
  CHECK(age(15, 71990) == 25);

  // Wildlife keeps to dry land on coasts and in marshes (terrain 7+).
  {
    World coast;
    coast.richTerrain = coast.groves = coast.coasts = coast.climate = true;
    int seen = 0;
    for (int x = -240; x <= 240; x += 80)
      for (int z : {330, 380})
        for (int tick = 0; tick < dayTicks; tick += 4000)
          for (auto &a : coast.wildlife(x, z, tick))
            if (!a.bird() && !a.dead) {
              seen++;
              CHECK(!coast.water(a.feet[0], a.feet[2]));
            }
    CHECK(seen > 50); // there are still animals near the shore
  }

  // At most one squirrel in a region, and only in some wooded ones.
  {
    World woods;
    woods.richTerrain = woods.groves = woods.coasts = woods.climate = true;
    set<Cell> seenIds;
    map<pair<int, int>, int> squirrels;
    int regions = 0;
    for (int x = -400; x <= 400; x += 52)
      for (int z = -400; z <= 400; z += 52, regions++)
        for (auto &a : woods.wildlife(x, z, 0))
          if (a.species() == Species::Squirrel && seenIds.insert(a.id).second)
            squirrels[{a.id[0], a.id[1]}]++;
    for (auto &[region, n] : squirrels)
      CHECK(n == 1);
    CHECK(!squirrels.empty() && int(squirrels.size()) < regions / 3);
  }

  // Punching: animals have health, panic when hit, and heal in time.
  {
    Game farm;
    auto &w2 = farm.w;
    auto &boxer = farm.people["Ty"];
    auto herd = w2.wildlife(9, -4, 0);
    auto deer = find_if(herd.begin(), herd.end(), [](auto &a) {
      return a.species() == Species::Deer && !a.young();
    });
    CHECK(deer != herd.end());
    auto aimAt = [&](const Animal &a) {
      // Stand 2 m south of it, on its level, and look at its middle.
      boxer.x = a.feet[0];
      boxer.z = a.feet[2] + 2;
      boxer.y = a.feet[1];
      boxer.in.yaw = 0;
      boxer.in.pitch = atan2(.83 - 1.6, 2.);
    };
    auto punchOnce = [&] {
      boxer.cooldown = 0;
      boxer.in.action = Action::Primary;
      boxer.step(w2, farm.people);
    };
    aimAt(*deer);
    punchOnce();
    CHECK(boxer.fx == Cue::Punch && w2.wounds.contains(deer->id) &&
          w2.wounds.at(deer->id).health == maxHealth(Species::Deer) - 1);
    // It panics: within a couple of seconds it has run well away.
    for (int t = 1; t <= 120; t++) {
      w2.time = t;
      farm.watchPlayers();
    }
    CHECK(hypot(w2.scared[deer->id].dx, w2.scared[deer->id].dz) > 6);
    // The panic and the wound travel with the wildlife state.
    {
      World copy;
      istringstream line(wildlifeState(w2));
      CHECK(readWildlife(line, copy) && copy.wounds.size() == 1 &&
            copy.wounds.at(deer->id).health == maxHealth(Species::Deer) - 1);
    }
    // Wounds heal after a while without another hit.
    w2.advance(HealTicks + 60);
    CHECK(w2.wounds.empty());
    // Enough punches bring it down, and punching the body takes its meat.
    w2.scared.clear();
    w2.time = 0;
    for (int i = 0; i < maxHealth(Species::Deer); i++)
      punchOnce();
    CHECK(w2.fallen.contains(deer->id) && !w2.wounds.contains(deer->id));
    int meat = boxer.meat;
    punchOnce();
    CHECK(boxer.meat == meat + 3 && w2.fallen.at(deer->id).taken);
  }
}
