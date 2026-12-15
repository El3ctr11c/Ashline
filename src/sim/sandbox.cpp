#include "sim/player.hpp"
#include "world/terrain.hpp"
using namespace std;
// Only small, entirely unsupported construction islands collapse.
// A bounded search leaves large structures intact.
void World::checkSupport(Cell removed) {
  auto structural = [](int b) {
    return b == Plank || b == Brick || b == Ramp || b == Slab;
  };
  set<Cell> checked;
  for (int face = 0; face < 6; face++) {
    Cell start = removed;
    start[face / 2] += face % 2 ? 1 : -1;
    if (!structural(get(start)) || !checked.insert(start).second)
      continue;
    vector<Cell> island{start};
    bool supported = false;
    for (size_t i = 0; i < island.size() && island.size() <= 128 && !supported;
         i++) {
      for (int j = 0; j < 6; j++) {
        Cell q = island[i];
        q[j / 2] += j % 2 ? 1 : -1;
        int b = get(q);
        if (structural(b)) {
          if (checked.contains(q) &&
              find(island.begin(), island.end(), q) == island.end()) {
            supported = true;
            break;
          }
          if (checked.insert(q).second)
            island.push_back(q);
        } else if (j == 2 &&
                   (isNatural(b) || b == Log || b == Redwood || isMachine(b))) {
          supported = true;
          break;
        }
      }
    }
    if (!supported && island.size() <= 128)
      for (auto q : island)
        put(q, Air);
  }
}

int World::fellTree(Cell cut) {
  // Only Log: a sequoia's Redwood is never felled whole (Player::mine).
  auto wood = [](int b) { return b == Log; };
  auto natural = [&](Cell c) { return !edits.contains(c); };
  // 1. The logs: everything wooden joined to the cut (also diagonally, for
  //    branches and leaning palms), never going below it.
  vector<Cell> logs{cut};
  set<Cell> seen{cut};
  for (size_t i = 0; i < logs.size() && logs.size() < 2500; i++)
    for (int dx = -1; dx <= 1; dx++)
      for (int dy = -1; dy <= 1; dy++)
        for (int dz = -1; dz <= 1; dz++) {
          Cell q{logs[i][0] + dx, logs[i][1] + dy, logs[i][2] + dz};
          if (q[1] >= cut[1] && wood(get(q)) && natural(q) &&
              seen.insert(q).second)
            logs.push_back(q);
        }
  // 2. The leaves: spread out through touching leaves, but only as far as
  //    3 m from one of this tree's logs, so the neighbours keep theirs.
  //    Index the log heights by column so that check is quick even for a
  //    sequoia with thousands of leaves.
  map<pair<int, int>, vector<int>> columns;
  for (Cell q : logs)
    columns[{q[0], q[2]}].push_back(q[1]);
  auto nearLog = [&](Cell c) {
    for (int dx = -3; dx <= 3; dx++)
      for (int dz = -3; dz <= 3; dz++)
        if (auto it = columns.find({c[0] + dx, c[2] + dz}); it != columns.end())
          for (int y : it->second)
            if (abs(y - c[1]) <= 3)
              return true;
    return false;
  };
  vector<Cell> leaves;
  for (size_t i = 0; i < logs.size() + leaves.size() && leaves.size() < 6000;
       i++) {
    Cell from = i < logs.size() ? logs[i] : leaves[i - logs.size()];
    for (int face = 0; face < 6; face++) {
      Cell q = from;
      q[face / 2] += face % 2 ? 1 : -1;
      // `seen` also remembers leaves already turned down, so each is
      // tested once.
      if (!seen.insert(q).second || !isLeaves(get(q)) || !natural(q) ||
          !nearLog(q))
        continue;
      leaves.push_back(q);
    }
  }
  for (Cell q : leaves)
    put(q, Air);
  for (Cell q : logs)
    put(q, Air);
  return logs.size();
}

// Creative shots leave cosmetic surface damage.
void Player::weaponAction(World &w, Action weapon) {
  Cue cue = weapon == Action::FirePulse  ? Cue::Pulse
            : weapon == Action::FireNova ? Cue::Nova
                                         : Cue::Blast;
  if (!creative || toolDelay)
    return;
  Animal animal;
  if (findAnimal(w, 32, animal) && !animal.dead) {
    w.hunt(animal);
    toolDelay = 16;
    emit(cue, {int(floor(animal.feet[0])), int(floor(animal.feet[1])),
               int(floor(animal.feet[2]))});
    return;
  }
  Cell hit, prior;
  if (!target(w, hit, prior, 32))
    return;
  toolDelay = weapon == Action::FirePulse  ? 10
              : weapon == Action::FireNova ? 24
                                           : 48;
  emit(cue, hit);
  shotMark(w, hit,
           weapon == Action::FirePulse  ? .09
           : weapon == Action::FireNova ? .16
                                        : .29);
}
void Player::shotMark(World &w, Cell hit, double size) const {
  w.markImpact(hit, {x, y + 1.6, z},
               {sin(in.yaw) * cos(in.pitch), sin(in.pitch),
                -cos(in.yaw) * cos(in.pitch)},
               size);
}

// The hole belongs to the surface, never to the editable voxel grid.
void World::markImpact(Cell cell, Point eye, Point direction, double size) {
  int b = get(cell);
  if (!b || cell[1] < 0 || cell[1] >= WorldHeight)
    return;
  double length = hypot(direction[0], direction[1], direction[2]);
  if (length < 1e-8)
    return;
  for (double &v : direction)
    v /= length;
  auto at = [&](double t) {
    Point p = eye;
    for (int d = 0; d < 3; d++)
      p[d] += direction[d] * t;
    return p;
  };
  Point n{}, p{};
  if (isNatural(b)) {
    // Smooth terrain can extend beyond the nominal block face.
    double mid = 0;
    for (int d = 0; d < 3; d++)
      mid += (cell[d] + .5 - eye[d]) * direction[d];
    double t = max(0., mid - 1.8);
    while (t <= mid + 1.8 && density(*this, at(t)) <= 0)
      t += .04;
    if (t > mid + 1.8)
      return;
    double lo = t - .04;
    for (int i = 0; i < 10; i++) {
      double m = (lo + t) / 2;
      if (density(*this, at(m)) > 0)
        t = m;
      else
        lo = m;
    }
    p = at(t);
    for (int d = 0; d < 3; d++) {
      Point a = p, c = p;
      a[d] -= .04;
      c[d] += .04;
      n[d] = density(*this, a) - density(*this, c);
    }
    double norm = hypot(n[0], n[1], n[2]);
    if (norm < 1e-7)
      return;
    for (double &v : n)
      v /= norm;
  } else {
    // Intersect the struck face instead of snapping to the block centre.
    Point low{double(cell[0]), double(cell[1]), double(cell[2])};
    Point high{low[0] + 1, low[1] + 1, low[2] + 1};
    if (b == Slab)
      high[1] -= .5;
    if ((b == Window || b == Door) && machines.contains(cell)) {
      int d = machines.at(cell).dir % 2 ? 0 : 2;
      low[d] += .435;
      high[d] -= .435;
    }
    double enter = -1e9, leave = 1e9;
    int face = -1;
    for (int d = 0; d < 3; d++) {
      if (abs(direction[d]) < 1e-8) {
        if (eye[d] < low[d] || eye[d] > high[d])
          return;
        continue;
      }
      double a = (low[d] - eye[d]) / direction[d],
             c = (high[d] - eye[d]) / direction[d];
      if (a > c)
        swap(a, c);
      if (a > enter) {
        enter = a;
        face = d;
      }
      leave = min(leave, c);
    }
    if (face < 0 || enter > leave || enter < 0)
      return;
    n[face] = direction[face] > 0 ? -1 : 1;
    p = at(enter);
  }
  addImpact({cell, p, n, size});
}

void World::addImpact(Impact mark) {
  if (impacts.size() >= 384)
    impacts.pop_front();
  impacts.push_back(mark);
  ++impactSerial;
}

void World::markLanding(const Flight &f, double size) {
  Point direction{};
  for (int d = 0; d < 3; d++)
    direction[d] = f.end[d] + .5 - f.start[d];
  markImpact(f.end, f.start, direction, size);
}
