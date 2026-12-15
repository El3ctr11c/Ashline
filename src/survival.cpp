#include "world.hpp"

// Two growth stages, staggered by location so farms don't all update at once.
// Only planted cells are scheduled. No chunk needs to stay loaded.
void World::grow(int clock) {
  if (clock % 60)
    return;
  for (auto it = growing.begin(); it != growing.end();) {
    Cell p = *it++;
    unsigned phase = (unsigned(p[0]) * 17u + unsigned(p[2]) * 31u) % 30;
    if ((clock / 60) % 30 == phase)
      put(p, get(p) == Sprout ? Young : Berry);
  }
}

void Player::metabolism() {
  constexpr double dt = 1. / 60;
  if (notice > 0)
    notice--;
  if (rest > 0)
    rest--;
  sprint = (in.keys & 32) && (in.keys & 15) && energy > 1;
  if (sprint) {
    energy = max(0., energy - 12 * dt);
    rest = 60;
  } else if (!rest)
    energy = min(100., energy + (food > 0 && water > 0 ? 9 : 3) * dt);
  food = max(0., food - (sprint ? .21 : .085) * dt);
  water = max(0., water - (sprint ? .38 : .14) * dt);
  if (!food || !water)
    health -= 2 * dt;
  else if (food >= 60 && water >= 60)
    health = min(100., health + .7 * dt);
}

void Player::respawn(World &w) {
  deaths++;
  for (auto &n : bag)
    n /= 2;
  meat /= 2;
  meals /= 2;
  berries /= 2;
  seeds /= 2;
  flask /= 2;
  health = 100;
  food = 55;
  water = 55;
  energy = 100;
  x = z = .5;
  y = 19;
  vy = 0;
  // Avoid a repeated fatal fall if the origin has been excavated.
  while (blocked(w))
    y++;
  while (!blocked(w))
    y -= .1;
  y += .1;
  in.action = 0;
  cooldown = 30;
  notice = 240;
  rest = 0;
}

void Player::interact(World &w, int action, Cell p,
                      const map<string, Player> &people) {
  int b = w.get(p);
  if (action == 5) {
    if (b == Pump) {
      flask = 3;
      water = 100;
    }
    if (b == Berry) {
      berries += 3;
      seeds++;
      w.put(p, Sprout);
    }
    return;
  }
  if (b != Grass && b != Earth)
    return;
  p[1]++;
  if (p[1] >= H || w.get(p))
    return;
  if (action == 8 && (creative || (seeds && flask))) {
    if (!creative) {
      seeds--;
      flask--;
    }
    w.put(p, Sprout);
  }
  if (action == 9 && (creative || (bag[Stone] >= 4 && bag[Ore] >= 2))) {
    if (overlaps(p))
      return;
    for (auto &[id, other] : people)
      if (other.overlaps(p))
        return;
    if (!creative) {
      bag[Stone] -= 4;
      bag[Ore] -= 2;
    }
    w.put(p, Pump);
  }
}
