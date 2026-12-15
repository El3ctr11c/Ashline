#include "player.hpp"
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

World::Felled World::fellTree(Cell cut) {
  Felled out;
  auto wood = [](int b) { return b == Log || b == Redwood; };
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
  for (Cell q : logs) {
    (get(q) == Redwood ? out.redwood : out.logs)++;
    put(q, Air);
  }
  return out;
}

// Creative effects share terrain edits with the sky events.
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
  int r = weapon == Action::FirePulse ? 0 : weapon == Action::FireNova ? 1 : 3;
  w.blast(hit, r);
}
void World::blast(Cell hit, int r) {
  World &w = *this;
  vector<Cell> removed;
  for (int x = -r; x <= r; x++)
    for (int y = -r; y <= r; y++)
      for (int z = -r; z <= r; z++) {
        Cell q{hit[0] + x, hit[1] + y, hit[2] + z};
        if (q[1] < 1 || q[1] >= WorldHeight || x * x + y * y + z * z > r * r ||
            !w.get(q))
          continue;
        w.put(q, Air);
        removed.push_back(q);
      }
  for (auto q : removed) {
    Cell above{q[0], q[1] + 1, q[2]};
    if (isCrop(w.get(above)) || w.get(above) == Pump)
      w.put(above, Air);
    w.checkSupport(q);
  }
}
