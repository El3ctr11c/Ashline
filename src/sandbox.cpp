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
        } else if (j == 2 && (isNatural(b) || b == Log || b == Redwood || isMachine(b))) {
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
