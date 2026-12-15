// ===========================================================================
//  tank.cpp  —  tanks: finding them, driving, the gun, and shots landing
// ===========================================================================
//  The tanks of the ruined cities. Parked ones are worked out from the seed
//  (World::parkedTankAt, worldgen.cpp); once someone drives or shoots one
//  it is stored in World::tanks, saved and sent like the airships.
//
//    World::tanksNear      used and parked tanks around a point
//    Player::enterTank     E beside a tank: climb in, or patch up a wreck
//    Player::driveTank     one tick inside: drive, turn the turret, fire
//    traceShot             where a shot from a gun will land
//    World::landShot       a shell or cannonball arrives
#include "sim/tank.hpp"
#include "sim/airship.hpp"
#include "sim/flight.hpp"
#include <utility>
using namespace std;
using namespace Armor;

// --- Where the tanks are
// ------------------------------------------------------
vector<BattleTank> World::tanksNear(double x, double z, double range) const {
  vector<BattleTank> out;
  for (auto &[id, t] : tanks)
    if (hypot(t.x - x, t.z - z) < range)
      out.push_back(t);
  if (!cities)
    return out;
  int i0 = floor((x - range) / CityBlock), i1 = floor((x + range) / CityBlock);
  int j0 = floor((z - range) / CityBlock), j1 = floor((z + range) / CityBlock);
  for (int i = i0; i <= i1; i++)
    for (int j = j0; j <= j1; j++) {
      Point at;
      double yaw;
      Cell id{i, j, 0};
      // The parking spots are all inset at least four cells from lot edges.
      if (x + range < i * CityBlock + 4 ||
          x - range > (i + 1) * CityBlock - 4 ||
          z + range < j * CityBlock + 4 || z - range > (j + 1) * CityBlock - 4)
        continue;
      if (tanks.contains(id) || !parkedTankAt(i, j, at, yaw) ||
          hypot(at[0] - x, at[2] - z) >= range)
        continue;
      out.push_back({id, at[0], at[1], at[2], yaw});
    }
  return out;
}
BattleTank *World::claimTank(Cell id) {
  if (auto it = tanks.find(id); it != tanks.end())
    return &it->second;
  Point at;
  double yaw;
  if (!cities || !parkedTankAt(id[0], id[1], at, yaw))
    return nullptr;
  return &(tanks[id] = {id, at[0], at[1], at[2], yaw});
}

// --- Saving and sending -----------------------------------------------------
string tankState(const World &w) {
  ostringstream out;
  out << setprecision(17) << w.tanks.size();
  for (auto &[id, t] : w.tanks)
    out << " " << id[0] << " " << id[1] << " " << id[2] << " " << t.x << " "
        << t.y << " " << t.z << " " << t.yaw << " " << t.turret << " " << t.gun
        << " " << t.armor << " " << t.treads;
  return out.str();
}
bool readTanks(istream &in, World &w) {
  size_t n;
  if (!(in >> n) || n > 10000)
    return false;
  map<Cell, BattleTank> read;
  for (size_t i = 0; i < n; i++) {
    BattleTank t;
    if (!(in >> t.id[0] >> t.id[1] >> t.id[2] >> t.x >> t.y >> t.z >> t.yaw >>
          t.turret >> t.gun >> t.armor >> t.treads) ||
        !(abs(t.x) < 30000 && abs(t.z) < 30000 && t.y > -10 &&
          t.y < WorldHeight + 10 && t.armor >= 0 && t.armor <= MaxArmor))
      return false;
    read[t.id] = t;
  }
  w.tanks = move(read);
  return true;
}

// --- Shots
// ----------------------------------------------------------------------
Flight traceShot(World &w, const map<string, Player> &people,
                 const Player *shooter, Point at, Point v, Projectile kind,
                 int ownShip, const Cell *ownTank) {
  Flight f{at, cellAt(at), w.time, kind};
  double gravity = shotGravity(kind);
  auto nearby = w.tanksNear(at[0], at[2], 300);
  Point pos = at;
  bool hit = false;
  int t = 0;
  while (!hit && t < 110) {
    t++;
    // Four small steps a tick, so nothing thin is jumped over.
    for (int sub = 0; sub < 4 && !hit; sub++) {
      for (int i = 0; i < 3; i++)
        pos[i] += v[i] / 4;
      Cell c = cellAt(pos);
      int b = w.get(c);
      hit = c[1] < 1 || (b && !isLitter(b) && !isCrop(b) && !isFluid(b));
      for (int j = 0; j < int(w.ships.size()) && !hit; j++)
        if (j != ownShip && w.ships[j].built &&
            Deck::insideShip(Deck::toLocal(w.ships[j], pos))) {
          hit = true;
          f.ship = j;
        }
      for (auto &tank : nearby)
        if (!hit && !(ownTank && tank.id == *ownTank) &&
            Armor::inside(tank, pos)) {
          hit = true;
          f.hitsTank = true;
          f.tank = tank.id;
        }
      // People in the open (inside a tank the armour takes the hit).
      for (auto &[name, other] : people)
        if (&other != shooter && !other.inTank &&
            (ownShip < 0 || other.aboard != ownShip) &&
            abs(other.x - pos[0]) < .45 && abs(other.z - pos[2]) < .45 &&
            pos[1] > other.y && pos[1] < other.y + 1.9)
          hit = true;
      f.end = c;
    }
    v[1] -= gravity;
  }
  f.travel = t;
  return f;
}

void World::wreckTank(BattleTank &t) {
  t.armor = 0;
  bursts.push_back({cellAt(toWorld(t, {0, 1, 0})), time, 30});
  bursts.push_back({cellAt(toWorld(t, {0, 2.5, PivotZ})), time, 0});
}

void World::landShot(const Flight &f) {
  bool shell = f.kind == Projectile::Shell;
  if (f.ship >= 0 && ships[f.ship].built) {
    auto &s = ships[f.ship];
    s.hull = max(0., s.hull - Deck::CannonDamage);
    if (s.hull == 0)
      wreckShip(f.ship);
  } else if (f.hitsTank) {
    if (auto *t = claimTank(f.tank); t && t->armor > 0) {
      t->armor = max(0., t->armor - (shell ? ShellDamage : BallDamage));
      if (t->armor == 0)
        wreckTank(*t);
    }
  } else if (shell) {
    constexpr int r = 2;
    Cell hit = f.end;
    vector<Cell> removed;
    for (int x = -r; x <= r; x++)
      for (int y = -r; y <= r; y++)
        for (int z = -r; z <= r; z++) {
          Cell q{hit[0] + x, hit[1] + y, hit[2] + z};
          if (q[1] < 1 || q[1] >= WorldHeight ||
              x * x + y * y + z * z > r * r || !get(q))
            continue;
          put(q, Air);
          removed.push_back(q);
        }
    for (auto q : removed) {
      Cell above{q[0], q[1] + 1, q[2]};
      if (isCrop(get(above)) || get(above) == Pump)
        put(above, Air);
      checkSupport(q);
    }
  } else
    markLanding(f, .27);
  bursts.push_back({f.end, time, shell ? 55 : 45});
}

// --- Getting in and out -----------------------------------------------------
bool Player::tankInReach(const World &w, BattleTank &out) const {
  double best = 2.6; // from the hull's side
  bool found = false;
  for (auto &t : w.tanksNear(x, z, 12)) {
    Point l = toLocal(t, {x, y, z});
    double gap =
        hypot(max(0., abs(l[0]) - HalfWidth), max(0., abs(l[2]) - HalfLength));
    if (gap < best && abs(l[1]) < 3) {
      best = gap;
      out = t;
      found = true;
    }
  }
  return found;
}
bool Player::enterTank(World &w) {
  BattleTank near;
  if (aboard >= 0 || !tankInReach(w, near))
    return false;
  auto *t = w.claimTank(near.id);
  if (!t)
    return false;
  if (t->armor <= 0) { // a wreck: plates patch it up enough to drive
    if (creative || bag[Plate]) {
      if (!creative)
        bag[Plate]--;
      t->armor = Repair;
      emit(Cue::Clank, feet());
    }
    return true;
  }
  inTank = true;
  driving = near.id;
  lead = noPin;
  vy = 0;
  x = t->x, y = t->y + .3, z = t->z;
  emit(Cue::Clank, feet());
  return true;
}
// Climb out of the hatch and down beside the tank, on its left if there is
// room, else its right, else on top.
void Player::leaveTank(World &w) {
  inTank = false;
  vy = 0;
  auto it = w.tanks.find(driving);
  if (it == w.tanks.end())
    return;
  auto &t = it->second;
  for (double side : {-1., 1.}) {
    Point out = toWorld(t, {side * (HalfWidth + .8), 0, 0});
    x = out[0], z = out[2];
    y = floor(t.y) + 1;
    while (y > 1 && !blocked(w))
      --y;
    while (y < WorldHeight && blocked(w))
      ++y;
    if (abs(y - t.y) < 3)
      return;
  }
  x = t.x, z = t.z, y = t.y + TurretTop;
}

// --- Driving
// ------------------------------------------------------------------ The ground
// under the tracks: the highest top of a solid block (not litter, plants or
// barbed wire, which it rolls over) at its corners and middle, looking from
// just above the highest step it can climb. Returns false if a wall stands in
// the way of the hull or the turret, a tank trap is under the tracks (that is
// what they are for), or the tank would drive into deep water.
static bool groundUnder(World &w, const BattleTank &t, double &ground) {
  ground = -1;
  bool trapped = false;
  int from = floor(t.y + Climb + .2);
  for (double lx : {-HalfWidth + .2, 0., HalfWidth - .2})
    for (double lz : {-HalfLength + .2, 0., HalfLength - .2}) {
      Point p = toWorld(t, {lx, 0, lz});
      int cx = floor(p[0]), cz = floor(p[2]);
      for (int y = from; y > from - 6 && y > 0; y--) {
        int b = w.get({cx, y, cz});
        if (b == TankTrap) { // not ground: the tank can't go here
          trapped = true;
          continue;
        }
        if (b && !isLitter(b) && !isCrop(b) && !isLeaves(b) &&
            b != BarbedWire && !isFluid(b)) {
          ground = max(ground, y + 1.);
          break;
        }
      }
    }
  if (ground < 0)
    ground = t.y - .4; // nothing under it at all: keep falling
  // The body, from just above the climbable step to the turret top.
  for (double lx : {-HalfWidth + .1, 0., HalfWidth - .1})
    for (double lz : {-HalfLength + .1, -1., 1., HalfLength - .1})
      for (double up : {Climb + .3, HullTop + .4, TurretTop - .1}) {
        Point p = toWorld(t, {lx, 0, lz});
        int b = w.get(cellAt({p[0], max(ground, t.y) + up, p[2]}));
        if (b && !isLitter(b) && !isCrop(b) && !isLeaves(b) &&
            b != BarbedWire && !isFluid(b))
          return false;
      }
  return !trapped && !(w.water(t.x, t.z) && ground < WaterLevel - .8);
}

// Separating axes of the two oriented hull rectangles.
static bool touches(const BattleTank &a, const BattleTank &b) {
  if (abs(a.y - b.y) >= TurretTop)
    return false;
  double c = abs(cos(a.yaw - b.yaw)), s = abs(sin(a.yaw - b.yaw));
  auto separated = [&](const BattleTank &t, const BattleTank &other) {
    auto local = toLocal(t, {other.x, other.y, other.z});
    return abs(local[0]) >= HalfWidth * (1 + c) + HalfLength * s ||
           abs(local[2]) >= HalfLength * (1 + c) + HalfWidth * s;
  };
  return !separated(a, b) && !separated(b, a);
}
// Would moving the tank from `now` to `next` push into anyone or anything?
// Only new contact counts: if something is already inside the hull (say a
// player who walked in during a laggy moment), the tank can still back away
// from it instead of freezing.
static bool occupied(World &w, const BattleTank &next, const BattleTank &now,
                     const map<string, Player> &people) {
  auto pushes = [&](Point feet, double radius, double height) {
    return overlaps(next, feet, radius, height) &&
           !overlaps(now, feet, radius, height);
  };
  for (auto &[id, p] : people) {
    if (p.inTank)
      continue;
    // Someone standing on the deck as it climbs a step is lifted with it
    // (liftOntoDeck in player.cpp), not in the way.
    if (next.y > now.y && next.x == now.x && next.z == now.z &&
        next.yaw == now.yaw && riding(now, {p.x, p.y, p.z}, .3))
      continue;
    if (pushes({p.x, p.y, p.z}, .3, 1.8))
      return true;
  }
  for (auto &[home, r] : w.walkers)
    if (!r.salvaged && pushes({r.x, 18, r.z}, .72, r.hp ? Walker::Height : .55))
      return true;
  for (auto &other : w.tanksNear(next.x, next.z, 7))
    if (other.id != next.id && touches(next, other) && !touches(now, other))
      return true;
  return false;
}
bool Player::driveTank(World &w, const map<string, Player> &people) {
  auto it = w.tanks.find(driving);
  if (it == w.tanks.end() || it->second.armor <= 0) {
    leaveTank(w); // knocked out: bail out
    return false;
  }
  auto &t = it->second;
  Action a = exchange(in.action, Action::None);
  if (a == Action::Use || a == Action::Helm) {
    leaveTank(w);
    return true;
  }
  if (!creative)
    metabolism();
  if (health <= 0) {
    leaveTank(w);
    respawn(w);
    return true;
  }
  useInventory(a); // eat and drink inside
  // The turret follows the look direction (relative to the hull).
  BattleTank rotated = t;
  rotated.turret = remainder(in.yaw, 6.283185307);
  if (rotated.turret != t.turret && !occupied(w, rotated, t, people))
    t.turret = rotated.turret;
  t.gun = clamp(in.pitch, GunLow, GunHigh);
  int k = in.keys;
  double ahead = !!(k & Move::Forward) - !!(k & Move::Back),
         turn = !!(k & Move::Right) - !!(k & Move::Left);
  BattleTank next = t;
  // Tracks turn the tank on the spot; reversing turns it the other way,
  // as a car's would.
  next.yaw = remainder(t.yaw + Turn * turn * (ahead < 0 ? -1 : 1), 6.283185307);
  next.x += Speed * ahead * sin(next.yaw);
  next.z -= Speed * ahead * cos(next.yaw);
  next.treads += Speed * ahead + .04 * abs(turn);
  double ground;
  if ((ahead || turn) && groundUnder(w, next, ground) &&
      ground <= t.y + Climb && !occupied(w, next, t, people)) {
    t = next;
    // Barbed wire under the tracks is crushed flat.
    for (double lx : {-HalfWidth + .3, 0., HalfWidth - .3})
      for (double lz = -HalfLength; lz <= HalfLength; lz += .9) {
        Point p = toWorld(t, {lx, 0, lz});
        for (int up = 0; up < 2; up++) {
          Cell c = cellAt({p[0], t.y + up + .1, p[2]});
          if (w.get(c) == BarbedWire)
            w.put(c, Air);
        }
      }
  }
  // Settle onto the ground: up a step at once, down at falling speed.
  groundUnder(w, t, ground);
  BattleTank settled = t;
  settled.y = ground >= t.y ? min(ground, t.y + Climb) : max(ground, t.y - .35);
  if (settled.y != t.y && !occupied(w, settled, t, people))
    t.y = settled.y;
  if (a == Action::Primary && !toolDelay) {
    double yaw = t.yaw + t.turret;
    Point dir{sin(yaw) * cos(t.gun), sin(t.gun), -cos(yaw) * cos(t.gun)};
    Point pivot = toWorld(t, {0, PivotY, PivotZ});
    Point muzzle{pivot[0] + dir[0] * Barrel, pivot[1] + dir[1] * Barrel,
                 pivot[2] + dir[2] * Barrel};
    Point v{dir[0] * ShellSpeed, dir[1] * ShellSpeed, dir[2] * ShellSpeed};
    w.flights.push_back(
        traceShot(w, people, this, muzzle, v, Projectile::Shell, -1, &t.id));
    toolDelay = Reload;
    emit(Cue::Cannon, cellAt(muzzle));
  }
  x = t.x, y = t.y + .3, z = t.z;
  return true;
}
