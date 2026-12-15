#pragma once
// ===========================================================================
//  tank.hpp  —  a tank's shape and numbers, shared by the simulation
//               (tank.cpp) and the drawing (scene.cpp)
// ===========================================================================
//  Like an airship (airship.hpp), a tank has its own TANK-LOCAL coordinates:
//  x to the right, y up from the bottom of the hull, z toward the back, so
//  the gun points to -z when the turret faces forward. toWorld() turns
//  them into world positions with the tank's heading.
#include "world.hpp"
#include <cmath>
#include <map>
#include <string>

struct Player;

namespace Armor {

constexpr double HalfWidth = 1.6;  // the hull, tracks included...
constexpr double HalfLength = 2.7; // ...and its length
constexpr double HullTop = 1.35;   // the top of the hull
constexpr double TurretTop = 2.3;  // ...and of the turret
constexpr double PivotY = 1.85;    // the gun's trunnion height...
constexpr double PivotZ = .25;     // ...a little behind the middle
constexpr double Barrel = 3.4;     // the gun's length
constexpr double MaxArmor = 200;
constexpr double ShellDamage = 50; // armour a tank shell takes off a tank
constexpr double BallDamage = 30;  // ...and an airship's cannonball
constexpr double Repair = 50;      // armour one plate puts back on a wreck
constexpr double Speed = .11, Turn = .022; // per tick, full ahead
constexpr double Climb = 1.15;             // the highest step the tracks get up
constexpr double GunLow = -.15, GunHigh = .45;
constexpr double ShellSpeed = 2.4; // metres per tick
constexpr int Reload = 90;         // ticks between shots

inline Point toWorld(const BattleTank &t, Point local) {
  double c = std::cos(t.yaw), n = std::sin(t.yaw);
  return {t.x + local[0] * c - local[2] * n, t.y + local[1],
          t.z + local[0] * n + local[2] * c};
}
inline Point toLocal(const BattleTank &t, Point world) {
  double dx = world[0] - t.x, dz = world[2] - t.z;
  double c = std::cos(t.yaw), n = std::sin(t.yaw);
  return {dx * c + dz * n, world[1] - t.y, -dx * n + dz * c};
}
// Is a world point inside the tank (hull or turret)? Shots stop there.
inline bool inside(const BattleTank &t, Point world) {
  Point l = toLocal(t, world);
  if (std::abs(l[0]) <= HalfWidth && std::abs(l[2]) <= HalfLength &&
      l[1] >= 0 && l[1] <= HullTop)
    return true;
  return std::abs(l[0]) <= 1.1 && std::abs(l[2] - PivotZ) <= 1.3 && l[1] >= 0 &&
         l[1] <= TurretTop;
}

} // namespace Armor

// Follow a shot fired from `at` with velocity `v` (metres per tick) under
// `gravity`, until it meets a block, an airship, a tank or a person, and
// return the flight that lands there. The shooter's own ship (shipIndex)
// or tank (tankId) is not hit. (tank.cpp)
Flight traceShot(World &w, const std::map<std::string, Player> &people,
                 const Player *shooter, Point at, Point v, Projectile kind,
                 int ownShip, const Cell *ownTank);
