#include "flight.hpp"
#include "terrain.hpp"
using namespace std;
vector<Animal> World::wildlife(double px, double pz, int tick) {
  vector<Animal> out;
  int gx = round(px / 52), gz = round(pz / 52);
  for (int i = gx - 1; i <= gx + 1; i++)
    for (int j = gz - 1; j <= gz + 1; j++)
      for (int n = 0; n < 7; n++) {
        Cell id{i, j, n};
        if (auto it = fallen.find(id); it != fallen.end()) {
          if (!it->second.taken)
            out.push_back({id, it->second.feet, 1., true});
          continue;
        }
        double phase = tick * 6.283185307 / 7200. + i * 7 + j * 4;
        if (n >= 2) {
          double a = phase * 2 + (n - 2) * .12;
          Point pos{i * 52 + 19 * sin(a), 32 + sin(a * 3) + (n - 2) * .43,
                    j * 52 - 7 + 15 * cos(a)};
          if (hypot(pos[0] - px, pos[2] - pz) < 52)
            out.push_back({id, pos, a + 1.570796});
          continue;
        }
        double a = phase + .43 * n, x = i * 52 + 7 + 5 * cos(a),
               z = j * 52 - 6 + 4 * sin(a) + n * 1.7;
        if (hypot(x - px, z - pz) > 47 || (rivers && bank(x, z) < 1.4))
          continue;
        double y = relief(floor(x), floor(z)) + 1;
        for (int step = 0; step < 4; step++)
          y += clamp(density(*this, {x, y, z}), -.35, .35);
        if (abs(density(*this, {x, y, z})) > .08 ||
            get({int(floor(x)), int(floor(y + 1)), int(floor(z))}))
          continue;
        out.push_back({id, {x, y, z}, atan2(-5 * sin(a), 4 * cos(a))});
      }
  return out;
}
static bool clearPath(World &w, Point a, Point b) {
  double d = hypot(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
  for (double i = .14; i < d - .1; i += .14) {
    Point p;
    Cell c;
    for (int k = 0; k < 3; k++) {
      p[k] = lerp(a[k], b[k], i / d);
      c[k] = floor(p[k]);
    }
    int v = w.get(c);
    if (isNatural(v) ? density(w, p) > 0
                     : v && !isCrop(v) && v != PineLeaves &&
                           !(v == Door && w.machines.at(c).charge))
      return false;
  }
  return true;
}
bool Player::findAnimal(World &w, double range, Animal &out) const {
  Point dir{sin(in.yaw) * cos(in.pitch), sin(in.pitch),
            -cos(in.yaw) * cos(in.pitch)},
      eye{x, y + 1.6, z};
  bool found = false;
  for (auto &a : w.wildlife(x, z, w.time)) {
    Point pos = a.feet;
    pos[1] += a.dead ? .19 : a.bird() ? 0 : .83;
    double d = 0, r = 0;
    for (int k = 0; k < 3; k++)
      d += (pos[k] - eye[k]) * dir[k];
    if (d < 0 || d > range)
      continue;
    for (int k = 0; k < 3; k++)
      r += pow(pos[k] - eye[k] - dir[k] * d, 2);
    if (r > pow(a.dead     ? .72
                : a.bird() ? .54
                           : .77,
                2) ||
        !clearPath(w, eye, pos))
      continue;
    range = d;
    out = a;
    found = true;
  }
  return found;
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
  if (action == Action::Knife) {
    Animal a;
    if (!findAnimal(w, 3., a))
      return;
    if (a.dead) {
      auto &rem = w.fallen.at(a.id);
      if (rem.taken)
        return;
      rem.taken = true;
      meat += a.bird() ? 1 : 3;
      w.faunaChanged = true;
    } else
      w.hunt(a);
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
  if (tick % 60 == 0 && erase_if(fallen, [&](auto &v) {
        return age(tick, v.second.since) >= 10800;
      }))
    faunaChanged = true;
  erase_if(bursts, [&](auto &b) { return age(tick, b.start) > 60; });
  erase_if(flights, [&](auto &f) {
    // Supply drops fall slowly (165 ticks); everything else lands in 36.
    bool drop = f.kind == Projectile::SupplyDrop;
    if (age(tick, f.birth) < (drop ? 165 : 36))
      return false;
    int r = drop ? 3 : f.kind == Projectile::CometRocket ? 2 : 4;
    blast(f.end, r);
    bursts.push_back({f.end, tick});
    return true;
  });
  if (dropDelay > 0)
    --dropDelay;
}
