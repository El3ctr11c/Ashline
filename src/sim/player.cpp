// ===========================================================================
//  player.cpp  —  one simulation tick for one player
// ===========================================================================
//  Player::step() is called 60 times a second for every player, by the
//  server online or by client.cpp offline. It reads the player's Input
//  (held keys, look direction, and at most one Action) and changes the
//  player and the world.
//
//  The player is a box 0.6 m wide and 1.8 m tall standing at (x, y, z),
//  where y is the height of the feet. Movement is tested one axis at a time:
//  move, and if the box now overlaps something solid, undo or adjust.
//
//  Other player systems live elsewhere:
//    survival.cpp  hunger, thirst, crops, pumps    wiring.cpp  signal wires
//    field.cpp     knife, rockets, cooking         sandbox.cpp creative guns
//    factory.cpp   machines                        flight.cpp  airships
#include "sim/player.hpp"
#include "sim/tank.hpp"
#include "world/terrain.hpp"
#include <utility>
using namespace std;

// --- Collision ---------------------------------------------------------------

bool Player::overlaps(Cell p) const {
  return x + .30 > p[0] && x - .30 < p[0] + 1 && y + 1.8 > p[1] &&
         y < p[1] + 1 && z + .30 > p[2] && z - .30 < p[2] + 1;
}

// How high the solid part of a ramp or slab is at position (x, z) inside
// cell p, from 0 to 1. A ramp rises toward the direction it faces.
static double shapeHeight(World &w, Cell p, double x, double z) {
  if (w.get(p) == Slab)
    return .5;
  auto it = w.machines.find(p);
  if (it == w.machines.end())
    return 1;
  double u = clamp(x - p[0], 0., 1.), v = clamp(z - p[2], 0., 1.);
  return array{1 - v, u, v, 1 - u}[it->second.dir];
}

// Does the player's box overlap anything solid? Two kinds of solid:
//  * building blocks are tested as cubes (or ramp/slab shapes), and
//  * natural terrain is smooth, so the terrain density field is sampled at
//    five heights along the player's centre line.
bool Player::blocked(World &w) const {
  if (!inTank && Armor::overlaps(w.tanksNear(x, z, 5), {x, y, z}, .3, 1.8))
    return true;
  auto [a, b, c] = feet();
  for (int i = a - 1; i <= a + 1; i++)
    for (int j = b; j <= b + 2; j++)
      for (int k = c - 1; k <= c + 1; k++) {
        Cell p{i, j, k};
        if (!overlaps(p))
          continue;
        int block = w.get(p);
        if (block == Door && w.machines.contains(p) && w.machines.at(p).charge)
          continue; // an open door
        if (block == Ramp || block == Slab) {
          if (y + 1e-6 < j + shapeHeight(w, p, x, z))
            return true;
        } else if (block && !isNatural(block) && !isLeaves(block) &&
                   !isCrop(block) && !isLitter(block) && block != BarbedWire &&
                   block != Torch && !isFluid(block))
          return true;
      }
  for (double h : {.00001, .42, .88, 1.32, 1.79})
    if (density(w, {x, y + h, z}) > 0)
      return true;
  return abs(x) > 30000 || abs(z) > 30000; // the edge of the world
}

// What is the player looking at? Marches along the view ray in 5 cm steps.
// On success `hit` is the cell looked at and `before` the empty cell in
// front of it (where a placed block would go).
bool Player::target(World &w, Cell &hit, Cell &before, double reach) const {
  Point dir{sin(in.yaw) * cos(in.pitch), sin(in.pitch),
            -cos(in.yaw) * cos(in.pitch)};
  auto point = [&](double t) { // the ray, t metres from the eye
    return Point{x + t * dir[0], y + 1.6 + t * dir[1], z + t * dir[2]};
  };
  Cell prev{int(floor(x)), int(floor(y + 1.6)), int(floor(z))};
  for (int n = 1; n <= reach * 20; n++) {
    double t = n * .05;
    Point p = point(t);
    Cell c{int(floor(p[0])), int(floor(p[1])), int(floor(p[2]))};
    int b = w.get(c);
    if ((b == Ramp || b == Slab) &&
        p[1] < c[1] + shapeHeight(w, c, p[0], p[2])) {
      hit = c;
      before = c == prev ? Cell{c[0], c[1] + 1, c[2]} : prev;
      return true;
    }
    if (b && b != Ramp && b != Slab && !isNatural(b) && !isFluid(b) &&
        c != prev) {
      hit = c;
      before = prev;
      return true;
    }
    if (density(w, p) > 0) {
      // Entered the smooth terrain somewhere in the last step: binary search
      // for the exact surface point, then ask density() which cells it
      // blends there.
      double lo = t - .05;
      for (int i = 0; i < 10; i++) {
        auto mid = (lo + t) / 2;
        if (density(w, point(mid)) > 0)
          t = mid;
        else
          lo = mid;
      }
      hit = c;
      before = prev;
      density(w, point(t), &hit, &before);
      if (!isNatural(w.get(hit)))
        return false;
      // Prefer an adjacent free cell on the side facing the player.
      Cell best = before;
      double cost = 1e9;
      for (int d = 0; d < 3; d++)
        for (int sign : {-1, 1}) {
          Cell q = hit;
          q[d] += sign;
          if (int b = w.get(q); b && !isFluid(b))
            continue;
          double dist = 0;
          for (int j = 0; j < 3; j++)
            dist += pow(q[j] + .5 - point(t)[j] + dir[j] * .22, 2);
          if (dist < cost) {
            cost = dist;
            best = q;
          }
        }
      before = best;
      return true;
    }
    prev = c;
  }
  return false;
}

// --- The tick ---------------------------------------------------------------

// A tank that climbed a step this tick rose under anyone standing on its
// deck. Lift them back on top of it, or they would be stuck in the hull.
static void liftOntoDeck(World &w, Player &p) {
  for (auto &t : w.tanksNear(p.x, p.z, 5)) {
    double deck = t.y + Armor::HullTop;
    if (p.y >= deck - 1e-6 || !Armor::riding(t, {p.x, p.y, p.z}, .3))
      continue;
    double old = p.y;
    p.y = deck;
    if (p.blocked(w))
      p.y = old;
    else
      p.vy = 0;
  }
}

void Player::step(World &w, const map<string, Player> &people) {
  if (toolDelay)
    toolDelay--;
  // Explosions that went off last tick hurt anyone close (cannonballs).
  for (auto &b : w.bursts)
    if (b.start == w.time && b.damage && !creative) {
      double d = hypot(b.center[0] + .5 - x, b.center[1] + .5 - (y + 1),
                       b.center[2] + .5 - z);
      health -= b.damage * max(0., 1 - d / 3.5);
    }
  if (operatingTurret() &&
      (in.action == Action::Helm || in.action == Action::ToggleCreative))
    turret = noPin;
  // In a tank, driving it replaces all below.
  if (inTank && driveTank(w, people))
    return;
  // Aboard an airship (or boarding one), the deck replaces all below.
  if ((aboard >= 0 || in.action == Action::Helm) && crew(w, people))
    return;
  if (in.action == Action::ToggleCreative) {
    in.action = Action::None;
    toggleCreative(w);
  }
  liftOntoDeck(w, *this);
  if (!creative)
    metabolism(); // hunger, thirst, stamina (survival.cpp)
  else
    sprint = in.keys & Move::Sprint;
  if (health <= 0) {
    respawn(w);
    return;
  }
  walk(w);
  if (creative)
    flyFreely(w);
  else if (!fallOrSwim(w))
    return;        // died on landing
  stepOntoDeck(w); // landed on (or walked into) an airship: aboard
  // Take this tick's action and clear it so it runs only once.
  act(w, exchange(in.action, Action::None), people);
}

void Player::toggleCreative(World &w) {
  if (!w.allowCreative)
    return;
  creative = !creative;
  vy = 0;
  emit(Cue::Creative, feet());
}

// --- Movement ---------------------------------------------------------------

void Player::walk(World &w) {
  int keys = in.keys;
  // forward = forward/back and strafe = right/left, each -1, 0 or 1.
  double forward = !!(keys & Move::Forward) - !!(keys & Move::Back),
         strafe = !!(keys & Move::Right) - !!(keys & Move::Left);
  // Metres per tick; dividing by the length keeps diagonals the same speed.
  double speed = (sprint ? .124 : .078) / max(1., hypot(forward, strafe));
  if (creative)
    speed *= in.creativeSpeed / 100.;
  else if (w.inWater(x, y, z))
    speed *= .65;
  // Barbed wire snags: wading through it is slow, and it scratches.
  if (!creative && (forward || strafe))
    for (int up : {0, 1})
      if (w.get(cellAt({x, y + up + .1, z})) == BarbedWire) {
        speed *= .3;
        health = max(0., health - .015);
        break;
      }
  // Turn "forward/strafe" into world x/z using the look direction (yaw).
  // Fast creative flight moves in steps of at most 0.25 m, so it can't
  // jump straight through a thin wall.
  double dx = speed * (forward * sin(in.yaw) + strafe * cos(in.yaw)),
         dz = speed * (-forward * cos(in.yaw) + strafe * sin(in.yaw));
  int steps = max(1, int(ceil(max(abs(dx), abs(dz)) / .25)));
  for (int i = 0; i < steps; i++) {
    slide(w, x, dx / steps);
    slide(w, z, dz / steps);
  }
  // Flowing water carries you along (water.cpp).
  if (!creative) {
    Point push = w.current(x, y, z);
    slide(w, x, push[0]);
    slide(w, z, push[2]);
  }
}

// Move `delta` along one axis (`axis` is x or z of this player). If that
// bumps into something, try stepping up to 0.16 m: enough to walk up gentle
// slopes of the smooth terrain, but not onto a 1 m building block, so walls
// still work as walls.
void Player::slide(World &w, double &axis, double delta) {
  if (!delta)
    return;
  double old = axis, base = y;
  axis += delta;
  if (!blocked(w))
    return;
  y = base + .16;
  if (vy != 0 || blocked(w)) { // in the air, or too steep: stop
    axis = old;
    y = base;
    return;
  }
  // Binary search for the lowest free height between base and base + 0.16.
  double lo = base, hi = y;
  for (int i = 0; i < 14; i++) {
    y = (hi + lo) * .5;
    if (blocked(w))
      lo = y;
    else
      hi = y;
  }
  y = hi;
}

// Creative mode: no gravity; Up and Down keys fly.
void Player::flyFreely(World &w) {
  double dy = .12 * (in.creativeSpeed / 100.) *
              (!!(in.keys & Move::Up) - !!(in.keys & Move::Down));
  int steps = max(1, int(ceil(abs(dy) / .25))); // as in walk()
  for (int i = 0; i < steps; i++) {
    double old = y;
    y = clamp(y + dy / steps, 1., double(WorldHeight + 12));
    if (blocked(w)) {
      y = old;
      break;
    }
  }
  vy = 0;
}

// Survival mode: gravity, swimming, jumping and fall damage. `vy` is the
// vertical speed in metres per tick; 0 means standing on the ground.
// Returns false if the player died.
bool Player::fallOrSwim(World &w) {
  int keys = in.keys;
  // In water blocks, float at their surface; in the sea, at sea level.
  double surface = w.fluidSurface(x, y + .55, z);
  bool inBlocks = surface > y + .55;
  bool afloat = inBlocks || w.swimming(x, y, z);
  bool grounded = vy == 0;
  if (afloat) // swim up/down, or bob toward the water surface
    vy = (keys & Move::Up) ? .095
         : (keys & Move::Down)
             ? -.07
             : clamp(((inBlocks ? surface : WaterLevel) - 1.3 - y) * .13, -.04,
                     .055);
  else
    vy = max(-.4, vy - .006); // gravity, capped at a terminal speed
  double base = y;
  // Walking on the ground: press down 0.18 m to follow downhill slopes.
  y += !afloat && grounded && (keys & Move::Walking) ? -.18 : vy;
  if (!blocked(w)) {
    if (!afloat && grounded)
      y = base + vy; // no ground within reach below: start falling
    return true;
  }
  // Landed (or hit the ceiling): binary search for the highest free y.
  double freeY = base, bad = y;
  for (int i = 0; i < 18; i++) {
    y = (freeY + bad) * .5;
    if (blocked(w))
      bad = y;
    else
      freeY = y;
  }
  y = freeY;
  if (abs(y - round(y)) < .00002)
    y = round(y); // snap tiny rounding errors so flat floors stay flat
  if (vy < -.25)
    health -= (-vy - .25) * 400; // fall damage
  if (health <= 0) {
    respawn(w);
    return false;
  }
  if (vy < 0 && (keys & Move::Up) && energy >= 8) { // jump
    vy = .14;
    energy -= 8;
    rest = 45;
  } else
    vy = 0;
  return true;
}

// --- Actions ----------------------------------------------------------------

static int miningTicks(int b, Tool tool) {
  if (isLitter(b) || isCrop(b))
    return 1;
  if (isLeaves(b) || b == Torch || b == Window)
    return 8;
  if (b == Grass || b == Soil || b == Sand || b == CanvasSkin ||
      b == RedCanvas || b == Thatch || b == Sandbag)
    return 24;
  bool wood = b == Log || b == Redwood || b == Timber || b == CharredLog ||
              b == Plank || b == Door || b == Bench || b == Crate ||
              b == Ramp || b == Slab;
  int ticks = wood                                         ? 90
              : (b == IronOre || b == Coal || b == Copper) ? 180
                                                           : 120;
  if (wood ? isHatchet(tool) : isPick(tool))
    ticks /= isStoneTool(tool) ? 3 : 6;
  return ticks;
}

void Player::act(World &w, Action a, const map<string, Player> &people) {
  auto previous = exchange(mining, {});
  if (operatingTurret()) {
    if (a == Action::Use || (in.keys & Move::Walking) ||
        w.get(turret) != GunTurret ||
        w.get({turret[0], turret[1] + 1, turret[2]}) != Air ||
        hypot(x - turret[0] - .5, y - turret[1], z - turret[2] - .5) > 5.5) {
      turret = noPin;
      return;
    }
    if (a == Action::Primary && !toolDelay)
      fieldShot(w, 40, 9, 10, true);
    return;
  }
  Tool tool = Tool::None;
  if (a >= Action::StonePick && a <= Action::IronHatchet) {
    tool = Tool(int(Tool::StonePick) + int(a) - int(Action::StonePick));
    if (!hasTool(tool))
      return;
    a = Action::Primary;
  }
  // Hand the specialised actions to their own systems. These checks rely
  // on the numbering in input.hpp: each group occupies a contiguous range.
  if (a == Action::Craft) {
    craft(w, in.slot);
    return;
  }
  if (a == Action::Pour) { // the flask (water.cpp)
    if (cooldown > 0)
      return;
    cooldown = 8;
    pour(w);
    return;
  }
  if (a >= Action::Knife) { // knife, rockets, cooking (field.cpp)
    fieldAction(w, a);
    return;
  }
  if (a >= Action::WireConnect) { // wiring mode (wiring.cpp)
    wiringAction(w, a);
    return;
  }
  if (a >= Action::FirePulse) { // creative weapons (sandbox.cpp)
    weaponAction(w, a);
    return;
  }
  // Mining and building wait out a short cooldown; Use and the rest don't.
  if (cooldown > 0) {
    --cooldown;
    if (a < Action::Use)
      return;
  }
  if (a == Action::None)
    return;
  if (a != Action::Primary || creative)
    cooldown = 8;
  if (a == Action::Place && in.slot == Scrap) {
    if (health < 100 && (creative || bag[Scrap] > 0)) {
      if (!creative)
        --bag[Scrap];
      health = min(100., health + 20);
      emit(Cue::Click, feet());
    }
    return;
  }
  if (useInventory(a))
    return;
  if (a == Action::Primary && punch(w)) {
    cooldown = 8;
    return;
  }
  if (a == Action::Use) {
    if (auto *r = findWalker(w, 3.5, true)) {
      r->salvaged = true;
      bag[Scrap] += 3;
      ++bag[Electronics];
      salvageNotice = 150;
      emit(Cue::Click, feet());
      return;
    }
  }
  if (a == Action::Use && enterTank(w)) // beside a tank: climb in
    return;

  // Everything below acts on the block the player is looking at.
  Cell p, q; // p: the block looked at; q: the free cell in front of it
  if (!target(w, p, q))
    return;
  int b = w.get(p);
  if (a == Action::Primary && creative && p[1] > 0) {
    breakInstantly(w, p);
    return;
  }
  if (a == Action::Primary) {
    if (p[1] <= 0 || energy < 2)
      return;
    int ticks =
        previous.target == p && previous.block == b && previous.tool == tool
            ? previous.ticks + 1
            : 1;
    int duration = miningTicks(b, tool);
    if (ticks < duration) {
      mining = {p, b, tool, ticks, duration};
      return;
    }
    cooldown = 8;
  }
  if (b == GunTurret && a == Action::Use) {
    if (w.get({p[0], p[1] + 1, p[2]}) != Air)
      return;
    for (auto &[id, other] : people)
      if (other.turret == p)
        return;
    turret = p;
    emit(Cue::Click, p);
    return;
  }
  if (b == Door && a == Action::Use) {
    toggleDoor(w, p, people);
    return;
  }
  if (isMachine(b) && (a == Action::Use || a == Action::Take ||
                       a == Action::Rotate || a == Action::Primary)) {
    if (a == Action::Primary) { // dismantling costs stamina
      if (energy < 2)
        return;
      energy -= 2;
      rest = 35;
    }
    operateMachine(w, p, a); // factory.cpp
    emit(a == Action::Primary ? Cue::Break : Cue::Click, p);
    return;
  }
  if (a >= Action::Use) { // pumps, berries, planting (survival.cpp)
    survivalAction(w, a, p, people);
    emit(Cue::Click, p);
    return;
  }
  if (a == Action::Primary && p[1] > 0) // never dig through the floor
    mine(w, p, b);
  if (a == Action::Place)
    place(w, q, in.slot, people);
}

// Eating, drinking and hand crafting: no block involved. Returns true if
// `a` was one of these.
bool Player::useInventory(Action a) {
  switch (a) {
  case Action::EatBerries:
    if (berries > 0 && food < 99.9) {
      berries--;
      food = min(100., food + 30);
    }
    return true;
  case Action::Drink:
    if (flask > 0 && water < 99.9) {
      flask--;
      water = min(100., water + 35);
    }
    return true;
  case Action::CraftPlanks: // 1 log -> 4 planks
    if (bag[Log] || bag[Redwood]) {
      --bag[bag[Redwood] && (in.slot == Redwood || !bag[Log]) ? Redwood : Log];
      bag[Plank] += 4;
    }
    return true;
  case Action::CraftBricks: // 2 rock -> 2 bricks
    if (bag[Rock] >= 2) {
      bag[Rock] -= 2;
      bag[Brick] += 2;
    }
    return true;
  default:
    return false;
  }
}

// Crops, pumps and litter stand on a block; they go when it does.
static void clearAbove(World &w, Cell p) {
  Cell above{p[0], p[1] + 1, p[2]};
  int b = w.get(above);
  if (isCrop(b) || b == Pump || isLitter(b) || b == BarbedWire)
    w.put(above, Air);
}

// Creative mode: remove the block at once and collect nothing.
void Player::breakInstantly(World &w, Cell p) {
  int b = w.get(p);
  if (b == Log && !w.edits.contains(p))
    w.fellTree(p); // the whole tree comes down (not sequoias: see mine())
  w.put(p, Air);
  w.checkSupport(p);
  emit(Cue::Break, p);
  clearAbove(w, p);
}

// Survival mode: dig up block `b` at p and put it in the bag.
void Player::mine(World &w, Cell p, int b) {
  if (energy < 2)
    return; // too tired
  energy -= 2;
  emit(b == Log || b == Redwood || b == Plank ? Cue::Wood : Cue::Break, p);
  rest = 35;
  if (isCrop(b)) {
    if (b == Berry)
      berries += 3;
    seeds++;
    w.put(p, Air);
    return;
  }
  if (b == Pump) { // gives back part of its cost
    bag[Rock] += 2;
    bag[IronOre]++;
    w.put(p, Air);
    return;
  }
  if (isLitter(b)) { // picked up off the ground
    if (b == Scrap)
      ++bag[Scrap];
    else
      bag[b == Stones ? Rock : Sticks] += b == Stones ? 1 : 2;
    w.put(p, Air);
    return;
  }
  clearAbove(w, p);
  // A tree's log: the whole tree comes down, and all its wood goes in the
  // bag (including this log, counted by fellTree). Giant sequoias are the
  // exception: their redwood is cut one block at a time.
  if (b == Log && !w.edits.contains(p)) {
    bag[Log] += w.fellTree(p);
    w.checkSupport(p);
    return;
  }
  if ((b == Hull || b == Grating) && !w.isEdited(p))
    ++bag[Scrap];
  else if (!isLeaves(b))
    bag[b == Grass ? Soil : b]++;
  w.put(p, Air);
  w.checkSupport(p); // trees and blocks left floating may fall
}

// A door is a column of Door blocks that open and close together. The
// machine `charge` of each block stores whether it is open.
void Player::toggleDoor(World &w, Cell p, const map<string, Player> &people) {
  int first = p[1], last = first;
  while (w.get({p[0], first - 1, p[2]}) == Door)
    --first;
  while (w.get({p[0], last + 1, p[2]}) == Door)
    ++last;
  bool opening = !w.machines.at(p).charge;
  if (!opening) // don't close a door on anybody
    for (int j = first; j <= last; j++) {
      Cell panel{p[0], j, p[2]};
      if (overlaps(panel))
        return;
      for (auto &[id, other] : people)
        if (other.overlaps(panel))
          return;
    }
  for (int j = first; j <= last; j++) {
    Cell panel{p[0], j, p[2]};
    w.machines.at(panel).charge = opening;
    w.machineChanges.insert(panel);
  }
  emit(Cue::Wood, p);
}

// Place block `slot` into the empty cell q, if the player carries one (or
// can afford its recipe) and nobody is standing there.
void Player::place(World &w, Cell q, int slot,
                   const map<string, Player> &people) {
  if (slot <= Air || slot >= Count)
    return;
  // Placing a prepared kit never charges the recipe a second time.
  bool haveBlock = (placeableFromBag(slot) || isMachine(slot)) && bag[slot] > 0;
  haveBlock |= creative && placeableFromBag(slot);
  if ((slot == Forge || slot == GunTurret) && !creative && !haveBlock)
    return;             // these kits are assembled at the crafting bench
  int there = w.get(q); // empty, or water (which the block replaces)
  if (!(haveBlock || affordable(slot)) || q[1] <= 0 || q[1] >= WorldHeight ||
      (there && !isFluid(there)) || overlaps(q))
    return;
  for (auto &[id, other] : people)
    if (other.overlaps(q))
      return;
  // The smooth terrain around a new block reshapes slightly, which could
  // push into someone nearby. Try the edit first, and take it back if it
  // would trap anybody, before telling clients about it with put().
  bool wasEdited = w.isEdited(q);
  w.setEdit(q, slot);
  bool unsafe = blocked(w);
  for (const auto &[id, other] : people)
    if (abs(other.x - q[0]) < 3 && abs(other.z - q[2]) < 3 && other.blocked(w))
      unsafe = true;
  if (unsafe) {
    if (wasEdited)
      w.setEdit(q, there);
    else
      w.clearEdit(q);
    return;
  }
  w.put(q, slot);
  emit(Cue::Place, q);
  if (!creative) {
    if (haveBlock)
      bag[slot]--;
    else { // build it from the recipe
      auto r = recipes[slot - Generator];
      bag[r.firstItem] -= r.firstCount;
      bag[r.secondItem] -= r.secondCount;
    }
  }
  if (isMachine(slot)) // face the way the player looks: 0..3 = N, E, S, W
    w.machines[q].dir = (int(round(in.yaw / 1.57079632679)) % 4 + 4) % 4;
}
