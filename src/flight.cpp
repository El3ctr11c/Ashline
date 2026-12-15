// ===========================================================================
//  flight.cpp  —  airships: building, boarding, crewing, cannons, power
// ===========================================================================
//  The layout of a ship (deck, stations, engine room) and its numbers are
//  in airship.hpp. This file is what happens aboard, one tick at a time:
//
//    Player::crew      everything a player aboard does in a tick
//      walkDeck        walk about the deck (ship-local coordinates)
//      steer           at the helm: fly the ship, using power
//      fireCannon      at a cannon: fire a cannonball where it aims
//      useDeck         E: take or leave a station, tend the engine room
//    World::advanceFleet   generators charge, wrecks return (each tick)
//    World::landCannonball a cannonball arrives: hull damage or a crater
#include "flight.hpp"
#include "airship.hpp"
#include <utility>
using namespace std;
using namespace Deck;

// --- Saving and sending the fleet -----------------------------------------
// "x y z yaw ... B built ... H condition ..." Older saves stop after the
// positions, or after B; what they lack keeps its default.
string fleetState(const World &w) {
  ostringstream out;
  out << setprecision(17);
  for (auto &s : w.ships)
    out << s.x << " " << s.y << " " << s.z << " " << s.yaw << " ";
  out << "B"; // which ships exist (older saves lack this: all built)
  for (auto &s : w.ships)
    out << " " << s.built;
  out << " H";
  for (auto &s : w.ships)
    out << " " << s.hull << " " << s.power << " " << s.cells << " " << s.fuel
        << " " << s.wreck << " " << s.rudder << " " << s.throttle;
  return out.str();
}
bool readFleet(istream &in, World &w) {
  auto ships = w.ships;
  for (auto &s : ships)
    if (!(in >> s.x >> s.y >> s.z >> s.yaw) ||
        !(abs(s.x) <= 29980 && abs(s.z) <= 29980 && s.y >= 32 && s.y <= 60 &&
          abs(s.yaw) <= 3.142))
      return false;
  string tag;
  if (in >> tag) {
    if (tag != "B")
      return false;
    for (auto &s : ships)
      if (!(in >> s.built))
        return false;
  }
  if (in >> tag) {
    if (tag != "H")
      return false;
    for (auto &s : ships)
      if (!(in >> s.hull >> s.power >> s.cells >> s.fuel >> s.wreck >>
            s.rudder >> s.throttle) ||
          !(s.hull >= 0 && s.hull <= MaxHull && s.cells >= 0 &&
            s.cells <= MaxCells && s.power >= 0 && s.power <= capacity(s) &&
            s.fuel >= 0 && s.fuel <= MaxFuel && s.wreck >= 0 &&
            s.wreck <= WreckReturn && abs(s.rudder) <= 1 &&
            abs(s.throttle) <= 1))
        return false;
  }
  w.ships = ships;
  return true;
}

// --- Where a ship may be ----------------------------------------------------
// Inside the band ships fly in, clear of the other ship, and with no block
// inside the balloon or the deck.
static bool clearance(World &w, const Airship &s, int index) {
  if (abs(s.x) > 29980 || abs(s.z) > 29980 || s.y < 32 || s.y > 60)
    return false;
  for (int i = 0; i < int(w.ships.size()); ++i) {
    auto &other = w.ships[i];
    if (i != index && other.built && abs(s.y - other.y) < 11 &&
        hypot(s.x - other.x, s.z - other.z) < 32)
      return false;
  }
  // Probe along the keel at intervals, and along both rails by the deck.
  for (int j = -15; j <= 15; j += 2) {
    bool overDeck = abs(j) <= HalfLength;
    for (double side : {-HalfBeam, 0., HalfBeam}) {
      if (side && !overDeck)
        continue;
      Point at = toWorld(s, {side, 0, double(j)});
      int x = floor(at[0]), z = floor(at[2]);
      for (int y = floor(s.y + (overDeck ? Floor - 1 : -4)); y <= s.y + 4; y++)
        if (w.get({x, y, z}))
          return false;
    }
  }
  return true;
}

bool World::launchAirship(Cell yard) {
  for (int i = 0; i < int(ships.size()); i++) {
    if (ships[i].built)
      continue;
    // Hover well above the yard, inside the band airships can fly in.
    Airship s{yard[0] + .5, clamp(yard[1] + 14., 32., 60.), yard[2] + .5, 0};
    s.power = BankSize / 2; // fresh from the yard, half charged
    for (int lift = 0; lift < 8 && !clearance(*this, s, i); lift++)
      s.y = min(60., s.y + 3);
    if (!clearance(*this, s, i))
      return false; // blocked: try again next time
    ships[i] = s;
    return true;
  }
  return false;
}

// --- The fleet, each tick (from World::advance) ---------------------------
void World::advanceFleet() {
  for (int i = 0; i < int(ships.size()); i++) {
    auto &s = ships[i];
    if (!s.built) {
      // Older worlds have no shipyards: a wreck comes back home in time.
      if (s.wreck > 0 && --s.wreck == 0)
        ships[i] = airshipHomes[i];
      continue;
    }
    // The biofuel generator burns while the bank has room.
    if (s.fuel > 0 && s.power < capacity(s)) {
      s.fuel--;
      s.power = min(capacity(s), s.power + Charging);
    }
    // Controls nobody holds drift back to the middle.
    s.rudder -= clamp(s.rudder, -.04, .04);
    s.throttle -= clamp(s.throttle, -.04, .04);
  }
}

// The hull gives out: explosions along the ship, and it is gone. Anyone
// aboard falls (Player::crew notices next tick).
void World::wreckShip(int i) {
  auto &s = ships[i];
  for (double z : {-12., -6., 0., 6., 12.})
    bursts.push_back({cellAt(toWorld(s, {0, 0, z})), time, 0});
  for (double z : {-5., 0., 5.})
    bursts.push_back({cellAt(toWorld(s, {0, Floor, z})), time, 30});
  s.built = false;
  s.hull = 0;
  s.wreck = richTerrain ? 0 : WreckReturn; // newer worlds rebuild at a yard
}

void World::landCannonball(const Flight &f) {
  if (f.ship >= 0 && ships[f.ship].built) {
    auto &s = ships[f.ship];
    s.hull = max(0., s.hull - CannonDamage);
    if (s.hull == 0)
      wreckShip(f.ship);
  } else
    blast(f.end, 1); // a small crater
  bursts.push_back({f.end, time, 45});
}

// --- Boarding and leaving ---------------------------------------------------
int Player::nearbyShip(const World &w) const {
  double best = 14;
  int pick = -1;
  for (int i = 0; i < int(w.ships.size()); i++) {
    auto &s = w.ships[i];
    double d = hypot(x - s.x, z - s.z);
    if (s.built && d <= best && y <= s.y + 5 && y >= 0) {
      best = d;
      pick = i;
    }
  }
  return pick;
}
// Climb the rope to the deck of a ship overhead: it needs a clear path up.
static bool board(Player &p, World &w) {
  int pick = p.nearbyShip(w);
  if (pick < 0)
    return false;
  auto &s = w.ships[pick];
  for (int k = floor(p.y + 1.8); k < s.y + Floor - 1; k++) {
    int block = w.get({int(floor(p.x)), k, int(floor(p.z))});
    if (block && !isLeaves(block))
      return false;
  }
  p.aboard = pick;
  p.station = -1;
  p.deck = boarding;
  p.lead = noPin;
  p.vy = 0;
  p.placeAboard(w);
  return true;
}
bool Player::stepOntoDeck(World &w) {
  for (int i = 0; i < int(w.ships.size()); i++) {
    auto &s = w.ships[i];
    if (!s.built)
      continue;
    Point at = toLocal(s, {x, y, z});
    // Feet from a little under the planks to head height above them, and
    // within the rails (the body may overhang them a little).
    if (at[1] < Floor - .6 || at[1] > Floor + 1.9 ||
        abs(at[0]) > HalfBeam + Body || abs(at[2]) > HalfLength + Body)
      continue;
    // Stand on the nearest free spot of deck: where we are if we can.
    Point spot{clamp(at[0], -HalfBeam + .5, HalfBeam - .5), Floor,
               clamp(at[2], -HalfLength + .5, HalfLength - .5)};
    for (double r = 0; !walkable(spot[0], spot[2]) && r < 4; r += .1)
      for (double a = 0; a < 6.28 && !walkable(spot[0], spot[2]); a += .5) {
        spot[0] = clamp(at[0], -2., 2.) + r * cos(a);
        spot[2] = clamp(at[2], -6.4, 6.4) + r * sin(a);
      }
    if (!walkable(spot[0], spot[2]))
      spot = boarding;
    spot[1] = max(Floor, min(at[1], Floor + 1.)); // land from a jump
    aboard = i;
    station = -1;
    deck = spot;
    lead = noPin;
    vy = min(vy, 0.);
    placeAboard(w);
    return true;
  }
  return false;
}
void Player::placeAboard(const World &w) {
  auto at = toWorld(w.ships[aboard], deck);
  x = at[0], y = at[1], z = at[2];
}
void Player::disembark(World &w) {
  aboard = station = -1;
  vy = 0;
  // Lower the player to the first walkable surface beneath them.
  y = floor(y);
  while (y < 66 && blocked(w))
    ++y;
  while (y > 1 && !blocked(w))
    --y;
  ++y;
}
void Game::carryCrew() {
  for (auto &[id, p] : people)
    if (p.aboard >= 0 && w.ships[p.aboard].built)
      p.placeAboard(w);
}

// --- A tick aboard
// ------------------------------------------------------------ Returns false if
// the player is not aboard after all, so the ordinary tick (walking on the
// ground, falling) runs instead.
bool Player::crew(World &w, const map<string, Player> &people) {
  if (aboard < 0) { // F4 on the ground: board a ship overhead, if any
    in.action = Action::None;
    board(*this, w);
    return true;
  }
  if (!w.ships[aboard].built) { // wrecked under our feet: fall
    aboard = station = -1;
    vy = 0;
    return false;
  }
  Action a = exchange(in.action, Action::None);
  if (a == Action::Helm) { // F4: down the rope
    disembark(w);
    return true;
  }
  if (!creative)
    metabolism();
  else
    sprint = in.keys & Move::Sprint;
  if (health <= 0) {
    aboard = station = -1;
    respawn(w);
    return true;
  }
  if (a == Action::Use)
    useDeck(w, people);
  else if (a == Action::Primary && gunning())
    fireCannon(w, people);
  else if (a == Action::DropBomb && piloting() && w.raids && !w.dropDelay) {
    Cell q = feet();
    while (q[1] > 1 && !w.get(q))
      --q[1];
    w.flights.push_back({{x, y, z}, q, w.time, Projectile::SupplyDrop});
    w.dropDelay = 300;
  } else
    useInventory(a); // eating and drinking work anywhere
  if (piloting())
    steer(w);
  else if (station < 0)
    walkDeck();
  placeAboard(w);
  return true;
}

// Walking about the deck: the same speeds as on the ground, kept inside
// the rails and out of the fittings. Space jumps.
void Player::walkDeck() {
  int keys = in.keys;
  double forward = !!(keys & Move::Forward) - !!(keys & Move::Back),
         strafe = !!(keys & Move::Right) - !!(keys & Move::Left);
  double speed = (sprint ? .124 : .078) / max(1., hypot(forward, strafe));
  auto clear = walkable;
  // in.yaw is ship-relative here, so this is the ground formula as-is.
  double dx = speed * (forward * sin(in.yaw) + strafe * cos(in.yaw)),
         dz = speed * (-forward * cos(in.yaw) + strafe * sin(in.yaw));
  if (clear(deck[0] + dx, deck[2]))
    deck[0] += dx;
  if (clear(deck[0], deck[2] + dz))
    deck[2] += dz;
  bool standing = deck[1] <= Floor && vy <= 0;
  if (standing && (keys & Move::Up) && (creative || energy >= 8)) {
    vy = .14;
    if (!creative) {
      energy -= 8;
      rest = 45;
    }
  }
  vy -= .006;
  deck[1] += vy;
  if (deck[1] <= Floor) {
    deck[1] = Floor;
    vy = 0;
  }
  if (deck[2] < CabinBack + Body && deck[1] + 1.8 > CabinRoof) {
    deck[1] = CabinRoof - 1.8; // bumped the cockpit roof
    vy = min(vy, 0.);
  }
}

// At the helm: W/S drive, A/D turn, Space/Ctrl climb and sink. Each costs
// power from the bank; with none left the ship just hangs in the air.
void Player::steer(World &w) {
  auto &s = w.ships[aboard];
  int k = in.keys;
  double ahead = !!(k & Move::Forward) - !!(k & Move::Back),
         turn = !!(k & Move::Right) - !!(k & Move::Left),
         lift = !!(k & Move::Up) - !!(k & Move::Down);
  double cost =
      abs(ahead) * DriveCost + abs(turn) * TurnCost + abs(lift) * LiftCost;
  if (!creative && s.power < cost)
    return;
  // Move the wheel and the throttle lever (advanceFleet eases them back).
  s.rudder = clamp(s.rudder + clamp(turn - s.rudder, -.12, .12), -1., 1.);
  s.throttle =
      clamp(s.throttle + clamp(ahead - s.throttle, -.12, .12), -1., 1.);
  if (!cost)
    return;
  auto next = s;
  next.yaw = remainder(s.yaw + .016 * turn, 6.28318530718);
  next.x += .13 * ahead * sin(next.yaw);
  next.z -= .13 * ahead * cos(next.yaw);
  next.y += .073 * lift;
  if (!clearance(w, next, aboard))
    return;
  if (!creative)
    next.power -= cost;
  s = next;
}

// A cannonball leaves the muzzle at 1.6 m per tick and falls under
// gravity. Follow it until it meets a block, another ship or a person:
// the flight lands there (World::advance) after the same number of ticks.
void Player::fireCannon(World &w, const map<string, Player> &people) {
  auto &s = w.ships[aboard];
  if (toolDelay || (!creative && s.power < ShotCost))
    return;
  double yaw = in.yaw, pitch = in.pitch;
  aimCannon(station, yaw, pitch);
  Point dir{sin(yaw) * cos(pitch), sin(pitch), -cos(yaw) * cos(pitch)};
  Point pivot = cannonPivot(station), muzzle;
  for (int i = 0; i < 3; i++)
    muzzle[i] = pivot[i] + dir[i] * 1.35;
  Point at = toWorld(s, muzzle);
  // The direction in world axes: turn it like a position, without moving.
  Point ahead = toWorld({0, 0, 0, s.yaw}, dir);
  constexpr double Speed = 1.6, Gravity = .012;
  Point v{ahead[0] * Speed, ahead[1] * Speed, ahead[2] * Speed};
  Flight f{at, cellAt(at), w.time, Projectile::Cannonball};
  Point pos = at;
  bool hit = false;
  int t = 0;
  while (!hit && t < 110) {
    t++;
    for (int sub = 0; sub < 4 && !hit; sub++) {
      for (int i = 0; i < 3; i++)
        pos[i] += v[i] / 4;
      Cell c = cellAt(pos);
      int b = w.get(c);
      hit = c[1] < 1 || (b && !isLitter(b) && !isCrop(b));
      for (int j = 0; j < int(w.ships.size()) && !hit; j++)
        if (j != aboard && w.ships[j].built &&
            insideShip(toLocal(w.ships[j], pos))) {
          hit = true;
          f.ship = j;
        }
      for (auto &[name, other] : people)
        if (&other != this && other.aboard != aboard &&
            abs(other.x - pos[0]) < .45 && abs(other.z - pos[2]) < .45 &&
            pos[1] > other.y && pos[1] < other.y + 1.9)
          hit = true;
      f.end = c;
    }
    v[1] -= Gravity;
  }
  f.travel = t;
  w.flights.push_back(f);
  toolDelay = 50;
  if (!creative)
    s.power -= ShotCost;
  emit(Cue::Cannon, cellAt(at));
}

// What E would do from where the player stands (see player.hpp): of the
// things within reach, the one most nearly in front of them. A post you
// stand right on counts first.
int Player::deckUse() const {
  if (aboard < 0)
    return -1;
  if (station >= 0)
    return station; // E again leaves it
  int pick = -1;
  double best = 1e9;
  auto consider = [&](int use, double tx, double tz, double reach, bool post) {
    double dx = tx - deck[0], dz = tz - deck[2], d = hypot(dx, dz);
    if (reach > Reach)
      return;
    // The angle between the look direction and the way to the thing.
    double off =
        post && d < 1 // standing on (or right by) a station
            ? -1
            : acos(clamp((dx * sin(in.yaw) - dz * cos(in.yaw)) / d, -1., 1.));
    if (off < best && off < 1.4) {
      best = off;
      pick = use;
    }
  };
  for (int i = 0; i < int(posts.size()); i++)
    consider(i, posts[i].x, posts[i].z,
             hypot(deck[0] - posts[i].x, deck[2] - posts[i].z), true);
  // Fittings count from their edge: stand next to them.
  pair<Box, Fitting> room[] = {{generator, Fitting::Generator},
                               {batteries, Fitting::Batteries},
                               {locker, Fitting::Repairs}};
  for (auto [b, kind] : room) {
    double gx = max({b.x0 - deck[0], 0., deck[0] - b.x1}),
           gz = max({b.z0 - deck[2], 0., deck[2] - b.z1});
    consider(-2 - int(kind), b.cx(), b.cz(), hypot(gx, gz) + .6, false);
  }
  return pick;
}

void Player::useDeck(World &w, const map<string, Player> &people) {
  auto &s = w.ships[aboard];
  int use = deckUse();
  if (use >= 0) {
    if (station == use) { // stand up
      station = -1;
      emit(Cue::Clank, feet());
      return;
    }
    for (auto &[name, other] : people)
      if (&other != this && other.aboard == aboard && other.station == use)
        return; // someone is already there
    station = use;
    deck = {posts[use].x, Floor, posts[use].z};
    vy = 0;
    emit(Cue::Clank, feet());
    return;
  }
  auto fitting = Fitting(-2 - use);
  if (fitting == Fitting::Generator) {
    // Feed it one item of biofuel: the first kind carried, in this order.
    for (int item :
         {Log, Redwood, Plank, Thatch, Sticks, PineLeaves, SequoiaLeaves}) {
      if ((!bag[item] && !creative) || s.fuel + biofuel(item) > MaxFuel)
        continue;
      if (!creative)
        bag[item]--;
      s.fuel += biofuel(item);
      emit(Cue::Clank, feet());
      return;
    }
  } else if (fitting == Fitting::Batteries) {
    if (s.cells < MaxCells && (creative || bag[Battery])) {
      if (!creative)
        bag[Battery]--;
      s.cells++;
      emit(Cue::Clank, feet());
    }
  } else if (fitting == Fitting::Repairs) {
    if (s.hull < MaxHull && (creative || bag[Plate])) {
      if (!creative)
        bag[Plate]--;
      s.hull = min(MaxHull, s.hull + 60);
      emit(Cue::Clank, feet());
    }
  }
}
