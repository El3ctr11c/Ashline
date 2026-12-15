// Ruined cities (terrain version 10) and the tanks parked in their streets.
#include "game.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <set>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
#include "flight.hpp"
#include "tank.hpp"
using namespace std;

int main() {
  Game g;
  auto &w = g.w;
  w.seed = 73;
  w.rivers = w.biomes = w.varied = w.richTerrain = w.groves = w.coasts =
      w.climate = w.tallPines = w.cities = true;

  // --- The city ------------------------------------------------------------
  // Find the nearest lot with a tank beside it: the city is there.
  int li = 0, lj = 0;
  Point park;
  double heading;
  bool found = false;
  for (int r = 0; r < 40 && !found; r++)
    for (int i = -r; i <= r && !found; i++)
      for (int j = -r; j <= r && !found; j++)
        if (max(abs(i), abs(j)) == r && w.parkedTankAt(i, j, park, heading))
          found = true, li = i, lj = j;
  CHECK(found);
  CHECK(w.biome(floor(park[0]), floor(park[2])) == Biome::City);
  // Streets are asphalt at the city's level; lots are concrete.
  int x0 = li * CityBlock, z0 = lj * CityBlock;
  CHECK(w.get({x0 + 3, int(CityLevel), z0 + 15}) == Asphalt);
  CHECK(w.get({x0 + 15, int(CityLevel), z0 + 3}) == Asphalt);
  // Around it: tall broken buildings, and cobble in the streets.
  int tall = 0, cobble = 0, street = 0, machines = 0;
  for (int i = li - 3; i <= li + 3; i++)
    for (int j = lj - 3; j <= lj + 3; j++)
      for (int u = 0; u < CityBlock; u++)
        for (int v = 0; v < CityBlock; v++) {
          int x = i * CityBlock + u, z = j * CityBlock + v;
          if (!w.paved(x, z))
            continue;
          tall += w.get({x, int(CityLevel) + 25, z}) == Concrete;
          // Generated terrain never holds machine blocks: they need state
          // in World::machines (the HUD and others look it up).
          for (int y = 1; y < WorldHeight; y++)
            machines += isMachine(w.get({x, y, z}));
          if (u < CityStreet || v < CityStreet) {
            street++;
            cobble += w.get({x, int(CityLevel) + 1, z}) == Cobble;
          }
        }
  cout << "city: " << tall << " tower cells at 25 m, " << cobble << "/"
       << street << " street cells with rubble\n";
  CHECK(tall > 50);
  CHECK(machines == 0);
  CHECK(cobble > street / 20 && cobble < street / 2);
  // The tank's spot is kept clear of rubble.
  for (int dx = -2; dx <= 2; dx++)
    for (int dz = -2; dz <= 2; dz++)
      CHECK(w.get({int(floor(park[0])) + dx, int(CityLevel) + 1,
                   int(floor(park[2])) + dz}) == Air);
  // Older worlds have no cities and no tanks.
  {
    World old;
    old.seed = 73;
    old.rivers = old.biomes = old.varied = old.richTerrain = old.groves =
        old.coasts = old.climate = old.tallPines = true;
    CHECK(old.biome(floor(park[0]), floor(park[2])) != Biome::City);
    CHECK(old.tanksNear(park[0], park[2], 200).empty());
  }

  // --- Getting in ---------------------------------------------------------
  auto &p = g.people["Ada"];
  p.creative = false;
  p.health = 20;
  Point side = Armor::toWorld({{}, park[0], park[1], park[2], heading},
                              {Armor::HalfWidth + 1, 0, 0});
  p.x = side[0], p.y = CityLevel + 1, p.z = side[2];
  auto step = [&](Action a = Action::None, int keys = 0, int ticks = 1) {
    for (int t = 0; t < ticks; t++) {
      p.in.action = t ? Action::None : a;
      p.in.keys = keys;
      p.step(w, g.people);
      w.advance(++g.clock);
    }
  };
  BattleTank near;
  CHECK(p.tankInReach(w, near) && near.id == (Cell{li, lj, 0}));
  CHECK(w.tanks.empty()); // parked: not stored yet
  step(Action::Use);
  CHECK(p.inTank && p.driving == (Cell{li, lj, 0}));
  CHECK(w.tanks.size() == 1);
  auto &t = w.tanks.at(p.driving);
  CHECK(abs(p.x - t.x) < .01 && abs(p.z - t.z) < .01);

  // --- Driving --------------------------------------------------------------
  // Along the street the tank was parked on (rubble a cobble high is
  // climbed; heaps may stop it, so only check it went a fair way).
  Point start{t.x, t.y, t.z};
  p.in.yaw = 0;
  step(Action::None, Move::Forward, 60);
  double moved = hypot(t.x - start[0], t.z - start[2]);
  cout << "drove " << moved << " m in 1 s\n";
  CHECK(moved > 3 && moved < 7);
  // Forward is along the heading.
  CHECK(((t.x - start[0]) * sin(t.yaw) - (t.z - start[2]) * cos(t.yaw)) > 0);
  CHECK(t.y >= CityLevel + .9 && t.y < CityLevel + 3.5);
  double yaw0 = t.yaw;
  step(Action::None, Move::Right, 30);
  CHECK(abs(remainder(t.yaw - yaw0 - 30 * Armor::Turn, 6.2831853)) < 1e-6);
  // The turret follows the look, the gun the pitch (within its limits).
  p.in.yaw = 1;
  p.in.pitch = 1.2;
  step();
  CHECK(abs(t.turret - 1) < 1e-9 && t.gun == Armor::GunHigh);
  p.in.pitch = 0;
  // A wall stops it: build one right ahead and drive into it.
  {
    BattleTank probe = t;
    Point ahead = Armor::toWorld(probe, {0, 0, -Armor::HalfLength - 1.5});
    for (int dx = -4; dx <= 4; dx++)
      for (int dz = -4; dz <= 4; dz++)
        for (int y = 0; y < 4; y++) {
          Point q = Armor::toWorld(
              probe, {double(dx), 0, -Armor::HalfLength - 1.5 + dz * .2});
          w.put({int(floor(q[0])), int(floor(t.y)) + y, int(floor(q[2]))},
                Concrete);
        }
    (void)ahead;
    step(Action::None, Move::Forward, 60);
    Point front = Armor::toWorld(t, {0, 0, -Armor::HalfLength});
    CHECK(!Armor::inside(t, {front[0], t.y + 1, front[2]}) ||
          w.get(cellAt({front[0], t.y + 1, front[2]})) == Air);
    double blocked = hypot(t.x - probe.x, t.z - probe.z);
    cout << "against a wall moved " << blocked << " m\n";
    CHECK(blocked < 1.6);
  }

  // --- The gun --------------------------------------------------------------
  // Another tank, parked 18 m in the direction the turret points.
  BattleTank &target = w.tanks[Cell{li + 100, lj, 0}];
  double aim = t.yaw + t.turret;
  target = {Cell{li + 100, lj, 0}, t.x + 18 * sin(aim), t.y,
            t.z - 18 * cos(aim), 0};
  // Clear the way (the wall built above, too).
  for (int d = 2; d < 22; d++)
    for (int s = -2; s <= 2; s++)
      for (int y = 0; y < 4; y++)
        w.put({int(floor(t.x + d * sin(aim) + s * cos(aim))),
               int(floor(t.y)) + y,
               int(floor(t.z - d * cos(aim) + s * sin(aim)))},
              Air);
  // A tick to settle, then fire and let the shell land.
  step();
  p.toolDelay = 0;
  step(Action::Primary);
  CHECK(p.toolDelay > 0);
  CHECK(w.flights.size() == 1 && w.flights[0].kind == Projectile::Shell &&
        w.flights[0].hitsTank && w.flights[0].tank == target.id);
  step(Action::None, 0, 20);
  CHECK(w.flights.empty());
  CHECK(target.armor == Armor::MaxArmor - Armor::ShellDamage);
  // Firing waits for the reload.
  step(Action::Primary);
  CHECK(w.flights.empty());
  for (int shot = 0; shot < 3; shot++) {
    p.toolDelay = 0;
    step(Action::Primary);
    step(Action::None, 0, 20);
  }
  CHECK(target.armor == 0);
  // A shell into the street leaves the paving intact.
  p.in.pitch = Armor::GunLow;
  p.in.yaw = 3.14159;
  step();
  p.toolDelay = 0;
  p.in.action = Action::Primary; // (stepped by hand: a short shot lands
  p.step(w, g.people);           // in the same tick it is fired)
  CHECK(w.flights.size() == 1 && !w.flights[0].hitsTank);
  Cell crater = w.flights[0].end;
  step(Action::None, 0, 20);
  CHECK(w.get(crater) != Air);

  // --- Saving, sending, and getting out
  // ---------------------------------------
  {
    istringstream in(tankState(w));
    World copy;
    CHECK(readTanks(in, copy) && copy.tanks == w.tanks);
    string line = state("Ada", p);
    CHECK(line.find(" V1 ") != string::npos);
    istringstream s(line);
    string id;
    Player back;
    CHECK(readState(s, id, back) && back.inTank && back.driving == p.driving);
    Player out = p;
    out.inTank = false;
    istringstream s2(state("Ada", out));
    CHECK(readState(s2, id, back) && !back.inTank);
  }
  step(Action::Use);
  CHECK(!p.inTank);
  CHECK(hypot(p.x - t.x, p.z - t.z) > Armor::HalfWidth);
  CHECK(!Armor::inside(t, {p.x, p.y + 1, p.z}));
  // The wreck needs a plate to drive again.
  p.x = target.x + Armor::HalfWidth + 1, p.z = target.z, p.y = target.y + 1;
  p.bag[Plate] = 1;
  step(Action::Use);
  CHECK(!p.inTank && target.armor == Armor::Repair && !p.bag[Plate]);
  step(Action::Use);
  CHECK(p.inTank && p.driving == target.id);

  // --- Burnt forests (terrain version 11) -----------------------------------
  {
    World b = w;
    b.tanks.clear();
    b.burnt = true;
    CHECK(w.biome(-40, 200) != Biome::Burnt); // off in version 10 worlds
    map<int, int> seen;
    int burntColumns = 0, nearCity = 0;
    for (int x = -400; x < 400; x += 2)
      for (int z = -400; z < 400; z += 2) {
        if (b.biome(x, z) != Biome::Burnt)
          continue;
        burntColumns++;
        bool city = false;
        for (int r = 10; r <= 160 && !city; r += 10)
          for (int k = 0; k < 16 && !city; k++)
            city = b.biome(x + r * cos(k * .3927), z + r * sin(k * .3927)) ==
                   Biome::City;
        nearCity += city;
        int h = b.height(x, z);
        for (int y = max(1, h - 3); y < min(WorldHeight, h + 8); y++)
          seen[b.get({x, y, z})]++;
      }
    cout << "burnt: " << burntColumns << " columns, " << nearCity
         << " near a city; snags " << seen[CharredLog] << " sandbags "
         << seen[Sandbag] << " wire " << seen[BarbedWire] << " traps "
         << seen[TankTrap] << "\n";
    CHECK(burntColumns > 500);
    CHECK(nearCity > burntColumns * 9 / 10); // they ring the cities
    for (int block : {CharredLog, Sandbag, BarbedWire, TankTrap})
      CHECK(seen[block] > 0);
    for (auto [block, n] : seen)
      CHECK(!isMachine(block));
  }
  // Tank traps stop a tank; barbed wire is crushed under it.
  {
    auto &t = w.tanks.at(p.driving);
    p.in.yaw = 0, p.in.pitch = 0;
    double y = t.y;
    // Clear a flat run ahead of the tank, 12 m long.
    for (int k = -4; k < 16; k++)
      for (int s = -3; s <= 3; s++) {
        Point q = Armor::toWorld(t, {double(s), 0, -double(k)});
        for (int up = 0; up < 5; up++)
          w.put({int(floor(q[0])), int(floor(y)) + up, int(floor(q[2]))}, Air);
        w.put({int(floor(q[0])), int(floor(y)) - 1, int(floor(q[2]))},
              Concrete);
      }
    Point wire = Armor::toWorld(t, {0, 0, -Armor::HalfLength - 1.5});
    Cell wireCell{int(floor(wire[0])), int(floor(y)), int(floor(wire[2]))};
    w.put(wireCell, BarbedWire);
    Point trap = Armor::toWorld(t, {0, 0, -Armor::HalfLength - 7});
    Cell trapCell{int(floor(trap[0])), int(floor(y)), int(floor(trap[2]))};
    w.put(trapCell, TankTrap);
    Point start{t.x, t.y, t.z};
    step(Action::None, Move::Forward, 150);
    double moved = hypot(t.x - start[0], t.z - start[2]);
    cout << "towards a tank trap moved " << moved << " m\n";
    CHECK(w.get(wireCell) == Air);   // crushed
    CHECK(moved > 3 && moved < 7.5); // stopped short of the trap
    CHECK(w.get(trapCell) == TankTrap);
    CHECK(abs(t.y - y) < .01); // not climbed onto it
  }
  // Barbed wire slows people on foot, and is not solid.
  {
    step(Action::Use); // out of the tank
    CHECK(!p.inTank);
    // Two lanes on a concrete floor far from anything: `a` walks the
    // clear one (x 5001), `slowed` the one strung with wire (x 5000).
    for (int z = 4988; z <= 5002; z++)
      for (int x : {5000, 5001})
        for (int y = 37; y < 45; y++)
          w.put({x, y, z}, y < 40                              ? Concrete
                           : y == 40 && x == 5000 && z <= 5000 ? BarbedWire
                                                               : Air);
    Player a = p, slowed = p;
    a.creative = slowed.creative = false;
    a.x = 5001.5, slowed.x = 5000.5;
    a.z = slowed.z = 5000.5;
    a.y = slowed.y = 40;
    a.in.yaw = slowed.in.yaw = 0;
    for (int t = 0; t < 30; t++) {
      a.in.keys = slowed.in.keys = Move::Forward;
      a.step(w, g.people);
      slowed.step(w, g.people);
    }
    cout << "walked " << 5000.5 - a.z << " m clear, " << 5000.5 - slowed.z
         << " m through wire\n";
    CHECK(5000.5 - slowed.z > .2);                  // not solid...
    CHECK(5000.5 - slowed.z < .5 * (5000.5 - a.z)); // ...but slow
    CHECK(slowed.health < a.health);
  }
  cout << "tank checks passed\n";
}
