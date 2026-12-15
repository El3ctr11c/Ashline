#include "sim/flight.hpp"
#include "sim/tank.hpp"
#include "world/terrain.hpp"
using namespace std;
// --- Wildlife
// ----------------------------------------------------------------- Animals
// live in 52 m regions. Each region has a deer herd, two rabbits and a flock of
// birds. An animal's day is a loop of time slots: in each slot it stays at one
// spot for a while (grazing, or perched), then moves to the next spot. Spots
// come from a hash of (animal, slot), so the same tick always gives the same
// position, here and on every client.

constexpr int RegionSize = 52;

static unsigned animalHash(Cell id, int salt, int seed) {
  return positionHash(id[0] * 31 + id[2], id[1] * 17 + salt, seed);
}
static double unit(unsigned h) { return (h % 10000) / 10000.; } // 0..1
static double smooth(double t) { return t * t * (3 - 2 * t); }

// A point `radius` around (cx, cz), picked by hash h.
static Point around(double cx, double cz, double radius, unsigned h) {
  double a = unit(h) * 6.2831853, r = radius * sqrt(unit(h / 10007));
  return {cx + r * cos(a), 0, cz + r * sin(a)};
}

// Where on the ground a creature at (x, z) stands, or false if it would be
// in a river or under something.
static bool groundAt(World &w, double x, double z, double &y) {
  if ((w.rivers && w.bank(x, z) < 1.4) || w.water(x, z))
    return false;
  y = w.groundLevel(floor(x), floor(z)) + 1;
  for (int step = 0; step < 4; step++)
    y += clamp(density(w, {x, y, z}), -.35, .35);
  return abs(density(w, {x, y, z})) < .08 &&
         !w.get({int(floor(x)), int(floor(y + 1)), int(floor(z))});
}

void Game::watchPlayers() {
  w.threats.clear();
  for (auto &[name, p] : people) {
    Point now{p.x, p.y, p.z};
    auto [last, first] = lastSeen.try_emplace(name, now);
    double speed = hypot(now[0] - last->second[0], now[2] - last->second[2]) *
                   TicksPerSecond;
    last->second = now;
    // Sprinting scares animals 12 m away, walking 7 m. The radius grows by
    // at most 3 m a second, so animals pushed out by it run off at a
    // believable pace instead of jumping; when you stop it shrinks by
    // 1.5 m a second, so they slowly come back.
    double target = first || speed > 20 ? 0 // teleported, not running
                    : speed > 5.5       ? 12
                    : speed > 1         ? 7
                                        : 0;
    auto &a = alarm[name];
    double grow = 3. / TicksPerSecond, shrink = 1.5 / TicksPerSecond;
    a = Threat{p.x, p.z, clamp(target, a.radius - shrink, a.radius + grow)};
    if (a.radius > 0)
      w.threats.push_back(a);
  }
  erase_if(alarm, [&](auto &e) { return !people.contains(e.first); });
  w.scareAnimals();
  erase_if(lastSeen, [&](auto &e) { return !people.contains(e.first); });
}

// Each tick, every animal near a threat works out where it would be safe:
// pushed out from each threat until nearly outside its radius. Its offset
// then moves toward that at no more than a running pace (6 m/s), so even
// when a player walks right through a herd the deer run round rather than
// jump. With no threat, the offset walks back to 0 at 1.5 m/s.
void World::scareAnimals() {
  constexpr double Run = 6. / TicksPerSecond, Return = 1.5 / TicksPerSecond;
  // A hurt animal panics: it runs from a point that wanders round where
  // it was hit from, so it zig-zags away instead of fleeing straight.
  auto panic = [&](const Cell &id, Threat &out) {
    auto it = wounds.find(id);
    if (it == wounds.end() || age(time, it->second.since) >= PanicTicks)
      return false;
    double t = age(time, it->second.since), phase = id[2] * 1.7 + id[0];
    out = {it->second.fromX + 6 * sin(t * .045 + phase),
           it->second.fromZ + 6 * cos(t * .031 + phase), 20};
    return true;
  };
  vector<Threat> near = threats; // where to look for animals to move
  for (auto &[id, wound] : wounds)
    if (age(time, wound.since) < PanicTicks)
      near.push_back({wound.fromX, wound.fromZ, 0});
  set<Cell> seen;
  for (auto &threat : near)
    for (auto &a : wildlife(threat.x, threat.z, time, false)) {
      if (a.bird() || a.dead)
        continue;
      Threat own;
      bool panicking = panic(a.id, own);
      if ((!panicking && threats.empty()) || !seen.insert(a.id).second)
        continue;
      auto &s = scared[a.id];
      // Where it is now, and how hard each threat inside its radius pushes
      // it (harder the closer the threat). Just outside a radius it holds
      // still rather than walking back in.
      double x = a.feet[0] + s.dx, z = a.feet[2] + s.dz, pushX = 0, pushZ = 0;
      bool wary = false;
      vector<Threat> fears = threats;
      if (panicking)
        fears.push_back(own);
      for (auto &t : fears) {
        double ax = x - t.x, az = z - t.z, d = max(.1, hypot(ax, az)),
               shy = t.radius * (a.small() ? .8 : 1);
        wary |= d < shy + 2;
        if (d < shy) {
          pushX += ax / d * (shy - d);
          pushZ += az / d * (shy - d);
        }
      }
      bool threatened = pushX || pushZ;
      double mx = threatened ? pushX
                  : wary     ? 0
                             : -s.dx,
             mz = threatened ? pushZ
                  : wary     ? 0
                             : -s.dz,
             step = hypot(mx, mz), limit = threatened ? Run : Return;
      if (step > limit) {
        mx *= limit / step;
        mz *= limit / step;
      }
      // A fleeing animal runs along the shore rather than into the water:
      // try the full step, then each half of it, then stand still.
      if (threatened && water(x + mx, z + mz)) {
        if (!water(x + mx, z))
          mz = 0;
        else if (!water(x, z + mz))
          mx = 0;
        else
          mx = mz = 0;
      }
      s.dx += mx;
      s.dz += mz;
      s.running = threatened && hypot(mx, mz) > .01;
      if (s.running)
        s.heading = atan2(mx, mz);
    }
  // Animals no player is near any more walk back to their routine.
  erase_if(scared, [&](auto &entry) {
    auto &[id, s] = entry;
    if (seen.contains(id))
      return false;
    double d = hypot(s.dx, s.dz);
    if (d <= Return)
      return true;
    s.dx -= s.dx / d * Return;
    s.dz -= s.dz / d * Return;
    s.running = false;
    return false;
  });
}

// The herd's species depends on the land around the region's centre: deer
// in woods, cows and sheep on open grass, sheep on cold slopes, pigs in
// forests and marshes. Herds round spawn are always deer.
Species World::species(int i, int j, int n) const {
  if (n >= 11)
    return Species::Squirrel;
  if (n >= 6)
    return Species::Bird;
  if (n >= 4)
    return Species::Rabbit;
  if (abs(i) <= 1 && abs(j) <= 1)
    return Species::Deer;
  unsigned roll = animalHash({i, j, 0}, 77, seed) % 10;
  switch (biome(i * RegionSize + 7, j * RegionSize - 6)) {
  case Biome::Forest:
  case Biome::Sequoia:
    return roll < 7 ? Species::Deer : Species::Pig;
  case Biome::Meadow:
  case Biome::Wildflowers:
    return roll < 4 ? Species::Cow : roll < 8 ? Species::Sheep : Species::Deer;
  case Biome::Savanna:
    return roll < 6 ? Species::Cow : Species::Deer;
  case Biome::Snow:
  case Biome::Mountain:
    return roll < 5 ? Species::Sheep : Species::Deer;
  case Biome::Marsh:
    return roll < 6 ? Species::Pig : Species::Deer;
  default:
    return Species::Deer;
  }
}

vector<Animal> World::wildlife(double px, double pz, int tick,
                               bool withScares) {
  vector<Animal> out;
  int gx = round(px / RegionSize), gz = round(pz / RegionSize);
  for (int i = gx - 1; i <= gx + 1; i++)
    for (int j = gz - 1; j <= gz + 1; j++) {
      // The herd's home drifts between spots every two minutes.
      int herdSlot = 7200, k = tick / herdSlot;
      double hu = smooth(double(tick % herdSlot) / herdSlot);
      auto homeAt = [&](int slot) {
        return around(
            i * RegionSize + 7, j * RegionSize - 6, 9,
            animalHash({i, j, 0}, (slot % (dayTicks / herdSlot)) + 1, seed));
      };
      Point a = homeAt(k), b = homeAt(k + 1);
      double homeX = lerp(a[0], b[0], hu), homeZ = lerp(a[2], b[2], hu);

      // Squirrels only live where there are trees.
      Biome land = biome(i * RegionSize + 7, j * RegionSize - 6);
      bool wooded = land == Biome::Forest || land == Biome::Sequoia ||
                    land == Biome::Snow || land == Biome::Marsh;
      for (int n = 0; n < AnimalsPerRegion; n++) {
        Animal animal{{i, j, n}, {}, 0};
        animal.kind = species(i, j, n);
        if (auto it = fallen.find(animal.id); it != fallen.end()) {
          if (!it->second.taken) {
            Animal body{animal.id, it->second.feet, 1., true};
            body.kind = animal.kind;
            out.push_back(body);
          }
          continue;
        }
        Species kind = animal.kind;
        // At most one squirrel, in about half the wooded regions.
        if (kind == Species::Squirrel &&
            (!wooded || n == 12 || animalHash({i, j, 0}, 31, seed) % 2))
          continue;
        bool small = animal.small();
        // Slot lengths divide the day, so the loop joins up at midnight.
        int slot = small                   ? 600
                   : kind == Species::Bird ? 1800
                                           : array{900, 1200, 1440, 1800}[n];
        int offset = animalHash(animal.id, 99, seed) % slot;
        int t = (tick + offset) % dayTicks, s = t / slot,
            slots = dayTicks / slot;
        double u = double(t % slot) / slot; // 0..1 through this slot
        auto spot = [&](int which) {
          double range = small ? 5 : 7;
          // Rabbits keep their own burrow a little away from the herd, and
          // squirrels their own tree.
          double dx[] = {11, -9, 6, -12}, dz[] = {-6, 8, 13, -5};
          int burrow = n == 4 ? 0 : n == 5 ? 1 : n == 11 ? 2 : 3;
          double cx = small ? homeX + dx[burrow] : homeX,
                 cz = small ? homeZ + dz[burrow] : homeZ;
          // Animals keep to dry land: if the spot is in the sea or a pool,
          // try a few others, and stay at home if they are all wet. (Only
          // near the player, since checking for water takes a while.)
          bool near = hypot(cx - px, cz - pz) < 100;
          for (int attempt = 0; attempt < 4; attempt++) {
            Point p =
                around(cx, cz, range,
                       animalHash(animal.id, which % slots + 3 + 1000 * attempt,
                                  seed));
            if (!near || !water(p[0], p[2]))
              return p;
          }
          return Point{cx, 0, cz};
        };
        Point from = spot(s), to = spot(s + 1), pos;
        // Never walk through water: if the way is wet, stay put.
        if (kind != Species::Bird && hypot(from[0] - px, from[2] - pz) < 100 &&
            water((from[0] + to[0]) / 2, (from[2] + to[2]) / 2))
          to = from;

        if (kind == Species::Bird) {
          // A loose flock circling high over the home, each bird on its own
          // ring; in some slots a bird lands to peck at the ground.
          unsigned h = animalHash(animal.id, s + 50, seed);
          double ring = 10 + 6 * unit(h / 3), speed = .9 + .3 * unit(h / 7);
          double angle = tick / 60. * speed / ring * 6 + n * 1.3;
          double groundY;
          bool lands = h % 3 == 0 && groundAt(*this, from[0], from[2], groundY);
          double sky = relief(floor(homeX), floor(homeZ)) + 13 + 2 * sin(n);
          Point flying{homeX + ring * cos(angle),
                       sky + sin(tick / 60. * .7 + n),
                       homeZ + ring * sin(angle)};
          // 0 = in the air, 1 = on the ground; glide down and back up.
          double landed = lands ? smooth(clamp((u - .15) * 8, 0., 1.)) *
                                      smooth(clamp((.85 - u) * 8, 0., 1.))
                                : 0;
          if (landed > 0)
            for (int c : {0, 2})
              pos[c] = lerp(flying[c], from[c], landed);
          else
            pos = flying;
          pos[1] = lands ? lerp(flying[1], groundY, landed) : flying[1];
          animal.feet = pos;
          animal.heading = landed > .99 ? unit(h) * 6.28 : -angle;
          animal.activity = landed > .99 ? Activity::Perched : Activity::Flying;
          animal.speed = landed > .99 ? 0 : speed * 4;
          if (hypot(pos[0] - px, pos[2] - pz) < 60)
            out.push_back(animal);
          continue;
        }

        // Ground animals: graze at `from`, then walk (rabbits: hop) to `to`
        // in the last part of the slot.
        double move = small ? .25 : .3;
        double walk = clamp((u - (1 - move)) / move, 0., 1.);
        for (int c : {0, 2})
          pos[c] = lerp(from[c], to[c], smooth(walk));
        double dx = to[0] - from[0], dz = to[2] - from[2];
        animal.activity = walk > 0 ? Activity::Walking : Activity::Grazing;
        animal.speed = walk > 0 && walk < 1
                           ? hypot(dx, dz) / (move * slot / 60.) * 1.5
                           : 0;
        animal.heading = walk > 0 ? atan2(dx, dz)
                                  : unit(animalHash(animal.id, s, seed)) * 6.28;
        if (animal.young()) { // the young one trails its mother
          pos[0] += 1.2;
          pos[2] += .8;
        }
        // Scared animals are off their usual spot (see scareAnimals).
        if (auto f = scared.find(animal.id); withScares && f != scared.end()) {
          pos[0] += f->second.dx;
          pos[2] += f->second.dz;
          if (f->second.running) {
            animal.activity = Activity::Fleeing;
            animal.heading = f->second.heading;
            animal.speed = small                  ? 6
                           : kind == Species::Cow ? 3.5
                           : kind == Species::Pig ? 4
                                                  : 5;
          }
        }
        if (hypot(pos[0] - px, pos[2] - pz) > 47 ||
            !groundAt(*this, pos[0], pos[2], pos[1]))
          continue;
        animal.feet = pos;
        out.push_back(animal);
      }
    }
  // Wildlife is sampled from a procedural path. Project animals that
  // would intersect a vehicle onto the nearest accessible side.
  auto nearby = tanksNear(px, pz, 66);
  for (auto &a : out) {
    if (a.dead)
      continue;
    double radius = a.bird() ? .18 : a.herd() ? .76 : .36;
    for (auto &t : nearby) {
      if (!Armor::overlaps(t, a.feet, radius, 1.6))
        continue;
      auto local = Armor::toLocal(t, a.feet);
      double width = Armor::HalfWidth + radius + .05,
             length = Armor::HalfLength + radius + .05;
      if (width - abs(local[0]) < length - abs(local[2]))
        local[0] = copysign(width, local[0]);
      else
        local[2] = copysign(length, local[2]);
      a.feet = Armor::toWorld(t, local);
      if (!a.bird())
        groundAt(*this, a.feet[0], a.feet[2], a.feet[1]);
    }
  }
  return out;
}

static bool clearPath(World &w, Point a, Point b,
                      const Cell *ignore = nullptr) {
  double d = hypot(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
  auto nearby = w.tanksNear(a[0], a[2], d + 4);
  for (double i = .14; i < d - .1; i += .14) {
    Point p;
    Cell c;
    for (int k = 0; k < 3; k++) {
      p[k] = lerp(a[k], b[k], i / d);
      c[k] = floor(p[k]);
    }
    for (auto &t : nearby)
      if ((!ignore || t.id != *ignore) && Armor::inside(t, p))
        return false;
    int v = w.get(c);
    if (isNatural(v) ? density(w, p) > 0
                     : v && !isCrop(v) && !isLeaves(v) && !isFluid(v) &&
                           !(v == Door && w.machines.at(c).charge))
      return false;
  }
  return true;
}
// A Warden needs a full three blocks of headroom on level ground.
static bool walkable(World &w, int x, int z) {
  int ground = w.get({x, 17, z});
  return (isCube(ground) || isNatural(ground)) && !w.get({x, 18, z}) &&
         !w.get({x, 19, z}) && !w.get({x, 20, z});
}
static bool lane(World &w, int x, int z) {
  int ground = w.get({x, 17, z});
  return (ground == Asphalt || ground == Plaster) && walkable(w, x, z);
}
static bool fits(World &w, const vector<BattleTank> &vehicles, double x,
                 double z) {
  if (Armor::overlaps(vehicles, {x, 18, z}, .72, Walker::Height))
    return false;
  for (double dx : {-.39, .39})
    for (double dz : {-.39, .39})
      if (!walkable(w, floor(x + dx), floor(z + dz)))
        return false;
  return true;
}
// When the direct route is blocked, search a small local grid. Choose the
// shortest path to the closest reachable square.
static void detour(World &w, const vector<BattleTank> &vehicles, Walker &r,
                   double x, double z) {
  Cell start{int(floor(r.x)), 18, int(floor(r.z))}, best = start;
  auto distance = [&](Cell c) { return hypot(x - c[0] - .5, z - c[2] - .5); };
  vector<Cell> queue{start};
  map<Cell, Cell> parent{{start, start}};
  for (size_t i = 0; i < queue.size(); ++i) {
    Cell c = queue[i];
    if (distance(c) < distance(best))
      best = c;
    if (distance(best) < .71)
      break;
    for (int k : {0, 2})
      for (int d : {-1, 1}) {
        Cell n = c;
        n[k] += d;
        if (abs(n[k] - start[k]) > 8 || parent.contains(n) ||
            !fits(w, vehicles, n[0] + .5, n[2] + .5))
          continue;
        parent[n] = c;
        queue.push_back(n);
      }
  }
  r.goalX = x;
  r.goalZ = z;
  for (Cell c = best; c != start; c = parent.at(c))
    r.route.push_front(c);
  if (r.route.empty())
    r.retry = 15;
}
static void seek(World &w, const vector<BattleTank> &vehicles, Walker &r,
                 double x, double z, double speed) {
  auto step = [&](double tx, double tz) {
    double dx = tx - r.x, dz = tz - r.z, d = hypot(dx, dz);
    if (d < .001)
      return true;
    double length = min(d, speed / TicksPerSecond);
    double nx = r.x + dx * length / d, nz = r.z + dz * length / d;
    for (auto &[id, other] : w.walkers)
      if (&other != &r && other.hp &&
          hypot(nx - other.x, nz - other.z) < 1.35 &&
          hypot(nx - other.x, nz - other.z) <
              hypot(r.x - other.x, r.z - other.z))
        return false;
    if (!fits(w, vehicles, nx, nz))
      return false;
    r.x = nx;
    r.z = nz;
    r.stride += length * 3.4;
    r.moving = true;
    if (!r.alert)
      r.heading = atan2(dx, dz);
    return true;
  };
  if (r.retry) {
    --r.retry;
    return;
  }
  if (hypot(x - r.goalX, z - r.goalZ) > 3)
    r.route.clear();
  if (r.route.empty()) {
    if (step(x, z))
      return;
    detour(w, vehicles, r, x, z);
    if (r.route.empty())
      return;
  }
  double wx = r.route.front()[0] + .5, wz = r.route.front()[2] + .5;
  if (!step(wx, wz)) {
    r.route.clear();
    r.retry = 6;
  } else if (hypot(wx - r.x, wz - r.z) < .01)
    r.route.pop_front();
}
void Player::updateWalkers(World &w) {
  if (salvageNotice)
    --salvageNotice;
  if (!w.cities || (w.walkers.empty() && w.time % 60))
    return;
  auto vehicles = w.tanksNear(x, z, 80);
  if (w.time % 60 == 0) {
    int i = floor(x / CityBlock), j = floor(z / CityBlock);
    for (int a = i - 2; a <= i + 2; a++)
      for (int b = j - 2; b <= j + 2; b++) {
        Cell home{a * CityBlock + 2, 18, b * CityBlock + 15};
        if (w.walkers.contains(home) || hypot(x - home[0], z - home[2]) > 56 ||
            !w.paved(home[0], home[2]) || !lane(w, home[0], home[2]) ||
            !fits(w, vehicles, home[0] + .5, home[2] + .5))
          continue;
        auto &r = w.walkers[home];
        unsigned roll = positionHash(a, b, w.seed ^ 0x4581) % 6;
        r.kind = roll == 0   ? Walker::Brute
                 : roll <= 2 ? Walker::Arc
                             : Walker::Patrol;
        r.x = home[0] + .5;
        r.z = home[2] + .5;
        r.direction = positionHash(a, b, w.seed) % 2 ? 1 : -1;
      }
  }
  erase_if(w.walkers, [&](auto &entry) {
    auto &[home, r] = entry;
    if (!r.hp)
      return age(w.time, r.down) >= 180 * TicksPerSecond;
    return hypot(x - r.x, z - r.z) > 74;
  });
  for (auto &[home, r] : w.walkers) {
    if (!r.hp)
      continue;

    for (const auto &b : w.bursts)
      if (b.start == w.time && b.damage) {
        double d = hypot(r.x - b.center[0] - .5, 19.5 - b.center[1] - .5,
                         r.z - b.center[2] - .5);
        if (d < 3.5)
          r.hurt(ceil(b.damage * (1 - d / 3.5)), w.time);
      }
    if (!r.hp)
      continue;
    if (r.flash)
      --r.flash;
    if (r.beam)
      --r.beam;
    r.moving = false;
    Point eye{r.x, 18 + Walker::Eye, r.z}, target{x, y + 1.25, z};
    BattleTank *vehicle =
        inTank && w.tanks.contains(driving) ? &w.tanks.at(driving) : nullptr;
    bool vulnerable =
        !inTank || (vehicle && vehicle->armor > 0 && r.kind != Walker::Patrol);
    bool near = !creative && vulnerable && aboard < 0 && !notice &&
                health > 0 && hypot(r.x - x, r.z - z, eye[1] - target[1]) < 16;
    bool visible =
        near && clearPath(w, eye, target, vehicle ? &driving : nullptr);
    if (visible || (near && r.alert)) {
      if (!r.alert) {
        r.sound = Cue::Clank;
        r.alert = true;
        r.route.clear();
        r.retry = 0;
      }
      r.heading = atan2(x - r.x, z - r.z);
      if (!visible)
        r.lock = 0;
      else if (++r.lock >= 90) {
        r.lock = 1;
        r.endpoint = target;
        r.beam = 9;
        if (vehicle) {
          vehicle->armor =
              max(0., vehicle->armor - (r.kind == Walker::Brute ? 50 : 25));
          if (vehicle->armor == 0)
            w.wreckTank(*vehicle);
        } else
          health = max(0., health - 8);
        r.sound = Cue::Pulse;
      }
      if (hypot(x - r.x, z - r.z) > (visible ? (vehicle ? 5. : 2.6) : 1.1))
        seek(w, vehicles, r, x, z, r.kind == Walker::Brute ? 2.1 : 2.8);
      continue;
    }
    if (r.alert) {
      r.alert = false;
      r.lock = 0;
      r.route.clear();
      r.retry = 0;
    }
    double laneX = home[0] + .5,
           laneZ = clamp(r.z, home[2] - 11.5, home[2] + 12.5);
    if (hypot(laneX - r.x, laneZ - r.z) > .001) {
      seek(w, vehicles, r, laneX, laneZ, 1.65);
      continue;
    }
    r.route.clear();
    r.retry = 0;
    double next = r.z + r.direction * 1.45 / TicksPerSecond;
    if (abs(next - home[2] - .5) > 12 ||
        !lane(w, home[0], floor(next + r.direction * .42)) ||
        !fits(w, vehicles, r.x, next))
      r.direction *= -1;
    else {
      r.z = next;
      r.stride += 1.45 * 3.4 / TicksPerSecond;
      r.moving = true;
    }
    r.heading = r.direction > 0 ? 0 : M_PI;
  }
}
Walker *Player::findWalker(World &w, double range, bool wreck) const {
  Point eye{x, y + 1.6, z}, dir{sin(in.yaw) * cos(in.pitch), sin(in.pitch),
                                -cos(in.yaw) * cos(in.pitch)};
  Walker *best = nullptr;
  for (auto &[home, r] : w.walkers) {
    if (r.salvaged || (r.hp == 0) != wreck)
      continue;
    Point center{r.x, 18 + (wreck ? .28 : Walker::Height / 2), r.z},
        half{.58, wreck ? .28 : Walker::Height / 2, .52};
    double lo = 0, hi = range;
    for (int k = 0; k < 3; k++) {
      double d = center[k] - eye[k];
      if (abs(dir[k]) < 1e-8) {
        if (abs(d) > half[k])
          hi = -1;
        continue;
      }
      double a = (d - half[k]) / dir[k], b = (d + half[k]) / dir[k];
      lo = max(lo, min(a, b));
      hi = min(hi, max(a, b));
    }
    if (lo > hi)
      continue;
    Point at = eye;
    for (int k = 0; k < 3; k++)
      at[k] += lo * dir[k];
    if (!clearPath(w, eye, at))
      continue;
    best = &r;
    range = lo;
  }
  return best;
}
bool Player::hitWalker(World &w, double range, int damage) const {
  auto *r = findWalker(w, range);
  if (!r)
    return false;
  r->hurt(damage, w.time);
  return true;
}
void Walker::hurt(int damage, int now) {
  if (!hp)
    return;
  flash = 12;
  hp = max(0, hp - damage);
  if (!hp) {
    down = now;
    alert = moving = false;
    beam = lock = 0;
    sound = Cue::Nova;
  }
}

bool Player::findAnimal(World &w, double range, Animal &out) const {
  Point dir{sin(in.yaw) * cos(in.pitch), sin(in.pitch),
            -cos(in.yaw) * cos(in.pitch)},
      eye{x, y + 1.6, z};
  bool found = false;
  for (auto &a : w.wildlife(x, z, w.time)) {
    Point pos = a.feet;
    // Aim at the middle of the body.
    Species k = a.species();
    pos[1] += a.dead                ? .19
              : k == Species::Deer  ? .83
              : k == Species::Cow   ? .85
              : k == Species::Pig   ? .45
              : k == Species::Sheep ? .6
              : a.small()           ? .15
                                    : 0;
    double d = 0, r = 0;
    for (int k = 0; k < 3; k++)
      d += (pos[k] - eye[k]) * dir[k];
    if (d < 0 || d > range)
      continue;
    for (int k = 0; k < 3; k++)
      r += pow(pos[k] - eye[k] - dir[k] * d, 2);
    double size = a.dead                ? .72
                  : k == Species::Deer  ? .77
                  : k == Species::Cow   ? .85
                  : k == Species::Pig   ? .6
                  : k == Species::Sheep ? .62
                  : a.small()           ? .4
                                        : .54;
    if (r > size * size || !clearPath(w, eye, pos))
      continue;
    range = d;
    out = a;
    found = true;
  }
  return found;
}
bool World::hurt(const Animal &a, double damage, double x, double z) {
  if (a.dead || fallen.contains(a.id))
    return false;
  auto [it, fresh] =
      wounds.try_emplace(a.id, Wound{maxHealth(a.species()), time, x, z});
  auto &wound = it->second;
  wound.health -= damage;
  wound.since = time;
  wound.fromX = x;
  wound.fromZ = z;
  faunaChanged = true;
  if (wound.health > 0)
    return false;
  wounds.erase(it);
  hunt(a);
  return true;
}
void World::hunt(const Animal &a) {
  if (fallen.contains(a.id))
    return;
  Point ground = a.feet;
  if (a.bird()) {
    ground[1] = relief(floor(ground[0]), floor(ground[2])) + 1;
    for (int i = 0; i < 5; i++)
      ground[1] += clamp(density(*this, ground), -.35, .35);
  }
  fallen[a.id] = {ground, time, false};
  faunaChanged = true;
}
// Take the meat from a carcass (once).
void Player::butcher(World &w, const Animal &a) {
  auto &rem = w.fallen.at(a.id);
  if (rem.taken)
    return;
  rem.taken = true;
  Species k = a.species();
  meat += k == Species::Cow                         ? 4
          : k == Species::Deer || k == Species::Pig ? 3
          : k == Species::Sheep                     ? 2
                                                    : 1;
  w.faunaChanged = true;
}
// A bare-handed punch at the animal in front, if there is one within
// reach (and nearer than any block): 1 damage, and it panics. Punching a
// carcass takes its meat. Returns false if there was no animal to hit.
bool Player::punch(World &w) {
  Animal a;
  if (hitWalker(w, 3.2, 1)) {
    emit(Cue::Punch, feet());
    return true;
  }
  if (!findAnimal(w, 3.2, a))
    return false;
  Cell hit, before;
  if (target(w, hit, before, 3.2)) {
    double block =
               hypot(hit[0] + .5 - x, hit[1] + .5 - (y + 1.6), hit[2] + .5 - z),
           animal =
               hypot(a.feet[0] - x, a.feet[1] + .5 - (y + 1.6), a.feet[2] - z);
    if (block + .5 < animal)
      return false; // the block is in the way: mine it instead
  }
  if (a.dead)
    butcher(w, a);
  else
    w.hurt(a, 1, x, z);
  cooldown = 20;
  emit(Cue::Punch, cellAt({a.feet[0], a.feet[1] + .5, a.feet[2]}));
  return true;
}
void Player::fieldShot(World &w, double reach, int damage, int delay,
                       bool mounted) {
  Player origin = *this;
  if (mounted)
    origin.turretView();
  toolDelay = delay;
  Animal animal;
  Cell hit, before;
  if (origin.hitWalker(w, reach, damage)) {
    emit(Cue::Rifle, origin.feet());
    return;
  }
  if (origin.findAnimal(w, reach, animal)) {
    if (!animal.dead)
      w.hurt(animal, damage, origin.x, origin.z);
  } else if (origin.target(w, hit, before, reach) && hit[1] > 0 &&
             hit[1] < WorldHeight && w.get(hit) != Air &&
             (!mounted || hit != turret)) {
    origin.shotMark(w, hit, mounted ? .135 : .09);
    emit(Cue::RifleImpact, hit);
    return;
  }
  emit(Cue::Rifle, origin.feet());
}
void Player::fieldAction(World &w, Action action) {
  // Cooking is free beside a lit campfire; elsewhere it burns a log.
  bool fire = w.nearLitCampfire({x, y, z}, 3);
  if (action == Action::Cook && meat > 0 && (creative || fire || bag[Log])) {
    --meat;
    if (!creative && !fire)
      --bag[Log];
    ++meals;
    emit(Cue::Click, feet());
    return;
  }
  if (action == Action::EatMeal && meals > 0 && food < 99.9) {
    --meals;
    food = min(100., food + 48);
    emit(Cue::Click, feet());
    return;
  }
  if (toolDelay)
    return;
  if (action == Action::Sword || action == Action::StoneSword) {
    bool stone = action == Action::StoneSword;
    if (!hasTool(stone ? Tool::StoneSword : Tool::Sword))
      return;
    Animal animal;
    if (!hitWalker(w, 3.5, stone ? 4 : 6) && findAnimal(w, 3.5, animal) &&
        !animal.dead)
      w.hurt(animal, stone ? 4 : 6, x, z);
    toolDelay = 26;
    emit(Cue::Sword, feet());
    return;
  }
  if ((action == Action::Spear && !hasTool(Tool::Spear)) ||
      (action == Action::Knife && !hasTool(Tool::Knife)))
    return;
  if (action == Action::Spear) {
    Animal animal;
    if (!hitWalker(w, SpearRange, 8) && findAnimal(w, SpearRange, animal) &&
        !animal.dead)
      w.hurt(animal, 8, x, z);
    toolDelay = 36;
    emit(Cue::Spear, feet());
    return;
  }
  if (action == Action::Rifle || action == Action::SparkPistol ||
      action == Action::StormCarbine || action == Action::AK47) {
    Tool gun = action == Action::AK47          ? Tool::AK47
               : action == Action::Rifle       ? Tool::Rifle
               : action == Action::SparkPistol ? Tool::SparkPistol
                                               : Tool::StormCarbine;
    if (!hasTool(gun))
      return;
    shotTool = gun;
    if (gun == Tool::AK47) {
      fieldShot(w, gunRange(gun), 6, 8);
      return;
    }
    bool pistol = gun == Tool::SparkPistol;
    fieldShot(w, gunRange(gun),
              gun == Tool::Rifle ? 12
              : pistol           ? 7
                                 : 4,
              gun == Tool::Rifle ? 72
              : pistol           ? 24
                                 : 13);
    return;
  }
  if (action == Action::Knife) {
    Animal a;
    if (hitWalker(w, 3., 4)) {
      toolDelay = 24;
      emit(Cue::Knife, feet());
      return;
    }
    if (!findAnimal(w, 3., a))
      return;
    if (a.dead)
      butcher(w, a);
    else
      w.hurt(a, 4, x, z);
    toolDelay = 24;
    emit(Cue::Knife, feet());
    return;
  }
  if (!creative ||
      (action != Action::CometRocket && action != Action::EmberRocket))
    return;
  Cell to, q;
  if (!target(w, to, q, 44))
    return;
  bool comet = action == Action::CometRocket;
  w.flights.push_back(
      {{x, y + 1.5, z},
       to,
       w.time,
       comet ? Projectile::CometRocket : Projectile::EmberRocket});
  toolDelay = 60;
  emit(comet ? Cue::CometRocket : Cue::EmberRocket, to);
}
void World::advance(int tick) {
  time = tick;
  if (tick % 60 == 0 && erase_if(wounds, [&](auto &v) {
        return age(tick, v.second.since) >= HealTicks;
      }))
    faunaChanged = true;
  if (tick % 60 == 0 && erase_if(fallen, [&](auto &v) {
        return age(tick, v.second.since) >= 10800;
      }))
    faunaChanged = true;
  erase_if(bursts, [&](auto &b) { return age(tick, b.start) > 60; });
  advanceFleet(); // flight.cpp
  vector<Flight> landed;
  erase_if(flights, [&](auto &f) {
    if (age(tick, f.birth) < flightTicks(f))
      return false;
    landed.push_back(f);
    return true;
  });
  for (auto &f : landed) {
    if (f.kind == Projectile::Cannonball || f.kind == Projectile::Shell) {
      landShot(f); // tank.cpp
      continue;
    }
    markLanding(f, f.kind == Projectile::CometRocket ? .24 : .36);
    bursts.push_back({f.end, tick});
  }
  if (dropDelay > 0)
    --dropDelay;
}
