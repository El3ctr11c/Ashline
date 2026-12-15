#include "flight.hpp"
#include <utility>
using namespace std;

string fleetState(const World &w) {
  ostringstream out;
  out << setprecision(17);
  for (auto &s : w.ships)
    out << s.x << " " << s.y << " " << s.z << " " << s.yaw << " ";
  out << "B"; // which ships exist (older saves lack this: all built)
  for (auto &s : w.ships)
    out << " " << s.built;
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
  w.ships = ships;
  return true;
}
static bool clearance(World &w, const Airship &s, int index);

bool World::launchAirship(Cell yard) {
  for (int i = 0; i < int(ships.size()); i++) {
    if (ships[i].built)
      continue;
    // Hover well above the yard, inside the band airships can fly in.
    Airship s{yard[0] + .5, clamp(yard[1] + 14., 32., 60.), yard[2] + .5, 0};
    for (int lift = 0; lift < 8 && !clearance(*this, s, i); lift++)
      s.y = min(60., s.y + 3);
    if (!clearance(*this, s, i))
      return false; // blocked: try again next time
    ships[i] = s;
    return true;
  }
  return false;
}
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
void Player::disembark(World &w) {
  helm = -1;
  vy = 0;
  // Lower the player to the first walkable surface beneath the cabin.
  y = floor(y);
  while (y < 66 && blocked(w))
    ++y;
  while (y > 1 && !blocked(w))
    --y;
  ++y;
}
static bool clearance(World &w, const Airship &s, int index) {
  if (abs(s.x) > 29980 || abs(s.z) > 29980 || s.y < 32 || s.y > 60)
    return false;
  for (int i = 0; i < int(w.ships.size()); ++i) {
    auto &other = w.ships[i];
    if (i != index && other.built && abs(s.y - other.y) < 11 &&
        hypot(s.x - other.x, s.z - other.z) < 32)
      return false;
  }
  // Probe the keel and the envelope at intervals along the centerline.
  for (int j = -15; j <= 15; j += 2) {
    int x = floor(s.x + j * sin(s.yaw)), z = floor(s.z - j * cos(s.yaw));
    for (int y = floor(s.y - (abs(j) <= 7 ? 7 : 4)); y <= s.y + 4; y++)
      if (w.get({x, y, z}))
        return false;
  }
  return true;
}
bool Player::fluxContact(World &w, Cell &hit) const {
  if (!creative || helm < 0)
    return false;
  Player view = *this;
  view.in.yaw += w.ships[helm].yaw;
  Cell prior;
  return view.target(w, hit, prior, 60);
}
void Player::fly(World &w, const map<string, Player> &people) {
  Action a = exchange(in.action, Action::None);
  if (helm < 0) {
    int pick = nearbyShip(w);
    if (pick < 0)
      return;
    for (auto &[name, p] : people)
      if (p.helm == pick)
        return;
    auto &s = w.ships[pick];
    // A boarding lift needs a clear vertical path to the cabin.
    for (int k = floor(y + 1.8); k < s.y - 4; k++) {
      int block = w.get({int(floor(x)), k, int(floor(z))});
      if (block && block != PineLeaves)
        return;
    }
    Player seat = *this;
    seat.x = s.x;
    seat.y = s.y - 6.6;
    seat.z = s.z;
    if (seat.blocked(w))
      return;
    helm = pick;
    lead = noPin;
    vy = 0;
  } else if (a == Action::Helm) {
    disembark(w);
    return;
  }
  if (!creative)
    metabolism();
  if (health <= 0) {
    helm = -1;
    respawn(w);
    return;
  }
  auto &s = w.ships[helm];
  int k = a == Action::Helm ? 0 : in.keys;
  if (k) {
    auto next = s;
    next.yaw =
        remainder(s.yaw + .016 * (!!(k & Move::Right) - !!(k & Move::Left)),
                  6.28318530718);
    double distance = (!!(k & Move::Forward) - !!(k & Move::Back)) * .13;
    next.x += distance * sin(next.yaw);
    next.z -= distance * cos(next.yaw);
    next.y += .073 * (!!(k & Move::Up) - !!(k & Move::Down));
    if (clearance(w, next, helm))
      s = next;
  }
  x = s.x;
  y = s.y - 6.6;
  z = s.z;
  if (a == Action::Primary && creative && !toolDelay) { // flux cannon
    Cell hit;
    if (fluxContact(w, hit)) {
      w.flights.push_back(
          {{x, y + 1.6, z}, hit, w.time, Projectile::FluxCannon});
      toolDelay = 90;
      emit(Cue::FluxCannon, feet());
    }
  }
  if (a == Action::DropBomb && w.raids && !w.dropDelay) {
    Cell q = feet();
    while (q[1] > 1 && !w.get(q))
      --q[1];
    w.flights.push_back({{x, y, z}, q, w.time, Projectile::SupplyDrop});
    w.dropDelay = 300;
  }
}
