#pragma once
// ===========================================================================
//  airship.hpp  —  the layout of an airship, shared by the simulation
//                  (flight.cpp) and the drawing (scene.cpp)
// ===========================================================================
//  An airship is a balloon with a deck hanging under it. People walk about
//  the deck, take the helm, man the cannons and tend the engine room.
//
//  Everything aboard is measured in SHIP-LOCAL coordinates, in metres from
//  the centre of the balloon:
//      x  to starboard (right, looking at the bow)
//      y  up
//      z  toward the stern; the bow points to -z
//  so a ship with heading 0 has the same axes as the world. A heading turns
//  local (x, z) the same way a look direction turns: see toWorld().
//
//  While aboard, a player's position is kept in these coordinates
//  (Player::deck), so the deck carries them along as the ship flies and
//  turns, and their look direction is relative to the ship.
#include "world/world.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace Deck {

// --- Shape ------------------------------------------------------------------
constexpr double Floor = -7;          // deck surface: where feet stand
constexpr double HalfBeam = 2.5;      // the deck is 5 m wide...
constexpr double HalfLength = 7;      // ...and 14 m long
constexpr double CabinRoof = -4.4;    // the cockpit's roof
constexpr double CabinBack = -3.8;    // the cockpit covers z -7 to here
constexpr double BalloonLength = 31;  // the envelope, along z
constexpr double BalloonRadius = 3.6; // its radius in the middle
constexpr double Reach = 1.5;         // how close you must stand to use things

// --- Condition and power --------------------------------------------------
constexpr double MaxHull = 300;
constexpr double CannonDamage = 34; // hull taken by one cannonball
constexpr double BankSize = 400;    // charge the built-in battery holds
constexpr double CellSize = 300;    // ...and each fitted battery adds
constexpr int MaxCells = 3;
constexpr double Charging = .04;      // charge per tick while fuel burns
constexpr double DriveCost = .012;    // per tick, going ahead or astern
constexpr double TurnCost = .004;     // per tick, turning
constexpr double LiftCost = .008;     // per tick, climbing or sinking
constexpr double ShotCost = 5;        // per cannonball
constexpr int MaxFuel = 60 * 60 * 12; // ticks of fuel the generator holds
constexpr int WreckReturn = 60 * 60;  // older worlds: a wreck returns after

inline double capacity(const Airship &s) {
  return BankSize + CellSize * s.cells;
}

// Biofuel: ticks of burning one item of each kind gives, or 0 if it doesn't
// burn. Anything that grew will do.
inline int biofuel(int item) {
  switch (item) {
  case Log:
  case Redwood:
    return 2700; // 45 s: 108 charge
  case Thatch:
    return 900;
  case Plank:
    return 700;
  case Sticks:
    return 500;
  case PineLeaves:
  case SequoiaLeaves:
    return 240;
  default:
    return 0;
  }
}

// --- Stations: places you stand to work the ship ------------------------
// Number 0 is the helm and 1 to 4 the cannons; Player::station holds one
// of these, or -1 while walking about.
struct Post {
  double x, z;   // where the operator stands
  double facing; // which way they face, as a ship-relative yaw
};
constexpr int Helm = 0, Cannons = 4;
constexpr std::array<Post, 5> posts{{
    {0, -4.6, 0},              // helm, facing the bow
    {-1.55, -1.6, -1.5707963}, // port cannons face left...
    {1.55, -1.6, 1.5707963},   // ...starboard ones right
    {-1.55, 2.4, -1.5707963},
    {1.55, 2.4, 1.5707963},
}};
// A cannon swivels on the rail beside its post.
inline Point cannonPivot(int station) {
  auto &p = posts[station];
  return {p.x < 0 ? -2.25 : 2.25, Floor + 1.15, p.z};
}
constexpr double CannonArc = 1.1; // radians either side of facing
constexpr double CannonLow = -.75, CannonHigh = .6; // pitch limits
// Keeps a cannon's aim (ship-relative yaw and pitch) inside its arc.
inline void aimCannon(int station, double &yaw, double &pitch) {
  double f = posts[station].facing;
  yaw = f +
        std::clamp(std::remainder(yaw - f, 6.283185307), -CannonArc, CannonArc);
  pitch = std::clamp(pitch, CannonLow, CannonHigh);
}

// The engine room at the stern: things you use with E, but don't stay at.
enum class Fitting { None, Generator, Batteries, Repairs };
struct Box { // a rectangle of deck, in local x and z
  double x0, z0, x1, z1;
  double cx() const { return (x0 + x1) / 2; }
  double cz() const { return (z0 + z1) / 2; }
};
constexpr Box generator{-2.3, 5.2, -.75, 6.8}, batteries{.75, 5.2, 2.3, 6.8},
    locker{-.5, 6.2, .5, 6.8}, console{-.75, -6.85, .75, -5.65};
// Things on the deck you can't walk through.
constexpr std::array<Box, 8> obstacles{{
    console,
    generator,
    batteries,
    locker,
    {-2.5, -2.0, -1.85, -1.2},
    {1.85, -2.0, 2.5, -1.2}, // cannon mounts
    {-2.5, 2.0, -1.85, 2.8},
    {1.85, 2.0, 2.5, 2.8},
}};
constexpr Point boarding{0, Floor, .6}; // where the boarding rope arrives

// Can a player stand at (x, z) on the deck: inside the rails, clear of
// the fittings? (Body is half a player's width.)
constexpr double Body = .3;
inline bool walkable(double x, double z) {
  if (std::abs(x) > HalfBeam - .15 - Body ||
      std::abs(z) > HalfLength - .15 - Body)
    return false;
  for (auto &b : obstacles)
    if (x > b.x0 - Body && x < b.x1 + Body && z > b.z0 - Body &&
        z < b.z1 + Body)
      return false;
  return true;
}

// --- Coordinates ----------------------------------------------------------
inline Point toWorld(const Airship &s, Point local) {
  double c = std::cos(s.yaw), n = std::sin(s.yaw);
  return {s.x + local[0] * c - local[2] * n, s.y + local[1],
          s.z + local[0] * n + local[2] * c};
}
inline Point toLocal(const Airship &s, Point world) {
  double dx = world[0] - s.x, dz = world[2] - s.z;
  double c = std::cos(s.yaw), n = std::sin(s.yaw);
  return {dx * c + dz * n, world[1] - s.y, -dx * n + dz * c};
}
// Is a ship-local point inside the ship (balloon or deck)? Cannonballs
// that reach such a point hit it.
inline bool insideShip(Point l) {
  double along = l[2] / (BalloonLength / 2),
         round = (l[0] * l[0] + l[1] * l[1]) / (BalloonRadius * BalloonRadius);
  if (along * along + round <= 1)
    return true;
  return std::abs(l[0]) <= HalfBeam + .1 && std::abs(l[2]) <= HalfLength + .1 &&
         l[1] >= Floor - .6 && l[1] <= CabinRoof + .2;
}

} // namespace Deck
