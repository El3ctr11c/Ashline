// ===========================================================================
//  water.cpp  —  flowing water
// ===========================================================================
//  Water blocks behave like Minecraft's water:
//
//   * A source (Water) stays where it is poured. Water spreading from it
//     gets one level weaker per cell it travels sideways: Flow7 next to
//     the source, down to Flow1 seven cells out, and no further.
//   * Water with an empty cell under it pours straight down as Falling
//     water instead of spreading. Where the fall lands, it spreads again
//     at full strength.
//   * Spreading water heads for the nearest drop within four cells, so it
//     runs downhill and pours off edges instead of making a big puddle.
//   * A cell between two sources, over solid ground, becomes a source too,
//     so a pool dug out and filled stays full ("infinite water").
//   * Take the source away and the water it fed shrinks back, one level
//     per step, until it is gone.
//
//  The sea and rivers are not blocks: scene.cpp draws them as flat sheets.
//  For flowing water, every empty cell below their surface counts as an
//  endless source, so a channel dug from the shore lets the sea in.
//
//  Moving water is a block edit like any other (World::put), so it is
//  saved and sent to clients the same way. Only the cells near a change
//  are looked at (World::fluidQueue), so still water costs nothing.
#include "sim/player.hpp"
#include "world/terrain.hpp"
using namespace std;

namespace {
constexpr int FlowTicks = TicksPerSecond / 4; // water moves every 0.25 s
// The most cells looked at per move. A big flood carries on over the next
// moves instead of stalling the game.
constexpr int MaxUpdates = 1500;
constexpr Cell sides[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};

Cell offset(Cell c, Cell d) { return {c[0] + d[0], c[1] + d[1], c[2] + d[2]}; }
Cell below(Cell c) { return {c[0], c[1] - 1, c[2]}; }
Cell above(Cell c) { return {c[0], c[1] + 1, c[2]}; }

// Things water washes away: litter, crops and torches.
bool washable(int b) { return isLitter(b) || isCrop(b) || b == Torch; }

// Can water run into cell c (holding b)? Empty cells and washable things,
// and weaker flowing water. Never the open sea, which is full already.
bool open(World &w, Cell c, int b) {
  return (b == Air || washable(b) || (isFluid(b) && b != Water)) && !w.seaAt(c);
}

// Does water at c pour down? Only when the cell under it is open.
// Water over the sea pours into it (and is gone).
bool drains(World &w, Cell c) {
  Cell d = below(c);
  return w.seaAt(d) || open(w, d, w.get(d));
}

// Is cell c next to the open sea, below its surface? Such a cell is part
// of the sea's endless water, so it fills as a source.
bool besideSea(World &w, Cell c) {
  if (c[1] >= WaterLevel)
    return false;
  for (auto d : sides)
    if (w.seaAt(offset(c, d)))
      return true;
  return false;
}

// What water at c (not a source) should be, judged from its neighbours:
// Falling if water is right above, otherwise one level weaker than the
// strongest water beside it, or Air if nothing feeds it any more.
int fed(World &w, Cell c) {
  if (isFluid(w.get(above(c))))
    return Falling;
  if (besideSea(w, c))
    return Water;
  int best = 0, sources = 0;
  for (auto d : sides) {
    Cell n = offset(c, d);
    int b = w.get(n);
    if (b == Water) {
      sources++;
      best = 7;
    } else if (b == Falling) {
      if (!drains(w, n)) // it has landed, and spreads from there
        best = max(best, 7);
    } else if (isFluid(b))
      best = max(best, fluidLevel(b) - 1);
  }
  // Two sources side by side make a third between them, if it has a floor.
  if (sources >= 2 && !drains(w, c))
    return Water;
  return best > 0 ? flowBlock(best) : Air;
}

// The ways water at c spreads: toward the nearest drop within four cells
// (if there are several equally near, all of them), or every way if there
// is none. Each way is searched as a small flood fill over open cells.
vector<Cell> ways(World &w, Cell c) {
  vector<Cell> out;
  int nearest = 5;
  for (auto d : sides) {
    Cell start = offset(c, d);
    if (!open(w, start, w.get(start)))
      continue;
    int distance = 5;
    vector<Cell> ring{start};
    set<Cell> seen{c, start};
    for (int step = 1; step <= 4 && distance > 4 && !ring.empty(); step++) {
      vector<Cell> next;
      for (Cell p : ring) {
        if (drains(w, p)) {
          distance = step;
          break;
        }
        for (auto e : sides) {
          Cell q = offset(p, e);
          if (seen.insert(q).second && open(w, q, w.get(q)))
            next.push_back(q);
        }
      }
      ring = move(next);
    }
    if (distance < nearest) {
      nearest = distance;
      out.clear();
    }
    if (distance == nearest)
      out.push_back(d);
  }
  return out;
}

// Change cell c to b, remembering that it changed during this move.
void change(World &w, Cell c, int b, set<Cell> &changed) {
  w.put(c, b);
  changed.insert(c);
}

// Move the water at one cell, if it should: grow, shrink or drain it, then
// let it pour down or spread. `changed` collects the cells changed during
// this move.
void update(World &w, Cell c, set<Cell> &changed) {
  int b = w.get(c);
  if (!isFluid(b)) {
    // An empty cell only fills by itself beside the sea. Other water
    // spreads into it (below).
    if ((b == Air || washable(b)) && !w.seaAt(c) && besideSea(w, c))
      change(w, c, Water, changed);
    return;
  }
  if (b != Water) {
    int now = fed(w, c);
    if (now != b)
      change(w, c, now, changed);
    if (now == Air)
      return;
    b = now;
  }
  if (drains(w, c)) {
    Cell d = below(c);
    if (!w.seaAt(d) && w.get(d) != Falling)
      change(w, d, Falling, changed);
    if (b != Water)
      return; // falling water doesn't spread sideways (a source does)
  }
  int level = b == Water || b == Falling ? 7 : fluidLevel(b) - 1;
  if (level < 1)
    return;
  for (auto d : ways(w, c)) {
    Cell n = offset(c, d);
    int nb = w.get(n);
    if (open(w, n, nb) && nb != Falling && fluidLevel(nb) < level)
      change(w, n, flowBlock(level), changed);
  }
}
} // namespace

bool World::seaAt(Cell c) {
  if (c[1] < 0 || c[1] >= WaterLevel || (!rivers && !coasts))
    return false;
  if (get(c) != Air)
    return false;
  // water() runs several noise functions, so remember each column.
  if (seaColumns.size() > 200000)
    seaColumns.clear();
  auto [it, fresh] = seaColumns.try_emplace({c[0], c[2]});
  if (fresh)
    it->second = water(c[0] + .5, c[2] + .5);
  return it->second;
}

void World::flowWater(int clock) {
  // Water loaded from a save carries on moving where it left off.
  if (!fluidsPrimed) {
    fluidsPrimed = true;
    for (auto &[c, b] : edits)
      if (isFluid(b) && b != Water)
        fluidQueue.insert(c);
  }
  if (clock % FlowTicks || fluidQueue.empty())
    return;
  // Take this move's cells; whatever they change queues the next move's.
  set<Cell> now;
  if (int(fluidQueue.size()) <= MaxUpdates)
    now.swap(fluidQueue);
  else {
    auto end = next(fluidQueue.begin(), MaxUpdates);
    now.insert(fluidQueue.begin(), end);
    fluidQueue.erase(fluidQueue.begin(), end);
  }
  // Water moves one cell per move: a cell that changed earlier in this
  // move waits for the next one (it is queued already).
  set<Cell> changed;
  for (Cell c : now)
    if (c[1] > 0 && c[1] < WorldHeight && !changed.contains(c))
      update(*this, c, changed);
}

double World::fluidSurface(double x, double y, double z) {
  Cell c = cellAt({x, y, z});
  int b = get(c);
  if (!isFluid(b))
    return -1;
  while (c[1] + 1 < WorldHeight && isFluid(get(above(c))))
    c[1]++;
  b = get(c);
  // A source fills 8/9 of its cell and the weakest flow 1/9.
  return c[1] + (b == Falling ? 1 : fluidLevel(b) / 9.);
}

bool World::inWater(double x, double y, double z) {
  return swimming(x, y, z) || fluidSurface(x, y + .55, z) > y + .55;
}

Point World::current(double x, double y, double z) {
  Cell c = cellAt({x, y + .2, z});
  int b = get(c);
  if (!isFluid(b) || b == Water)
    return {0, 0, 0};
  if (b == Falling)
    return {0, -.02, 0};
  // Water runs from stronger cells toward weaker ones and open space.
  double dx = 0, dz = 0;
  for (auto d : sides) {
    Cell n = offset(c, d);
    int nb = get(n);
    double fall = isFluid(nb)          ? fluidLevel(b) - fluidLevel(nb)
                  : open(*this, n, nb) ? fluidLevel(b)
                                       : 0;
    dx += d[0] * fall, dz += d[2] * fall;
  }
  double length = hypot(dx, dz);
  if (length < 1e-9)
    return {0, 0, 0};
  return {.03 * dx / length, 0, .03 * dz / length};
}

// RMB with the flask: scoop up the water looked at (a source block, the
// sea or a river), or pour a source block out in front of the block
// looked at. The flask holds three; in creative it never runs dry.
void Player::pour(World &w) {
  Point dir{sin(in.yaw) * cos(in.pitch), sin(in.pitch),
            -cos(in.yaw) * cos(in.pitch)};
  Cell hit, before;
  bool aimed = target(w, hit, before);
  double reach = 5;
  if (aimed)
    reach = hypot(hit[0] + .5 - x, hit[1] + .5 - (y + 1.6), hit[2] + .5 - z);
  // Water between the eye and the block looked at.
  Cell eye = cellAt({x, y + 1.6, z});
  for (double t = .05; t < reach; t += .05) {
    Cell c = cellAt({x + t * dir[0], y + 1.6 + t * dir[1], z + t * dir[2]});
    if (c == eye)
      continue;
    int b = w.get(c);
    bool sea = w.seaAt(c);
    if (b != Water && !sea)
      continue; // only still water can be scooped, not a current
    if (!creative && flask >= 3)
      break; // full: pour instead
    if (!creative)
      flask++;
    if (b == Water)
      w.put(c, Air); // the sea never runs out
    emit(Cue::Splash, c);
    return;
  }
  if (!aimed || (!creative && flask <= 0))
    return;
  int b = w.get(before);
  if (!open(w, before, b) || before[1] <= 0 || before[1] >= WorldHeight)
    return;
  if (!creative)
    flask--;
  w.put(before, Water);
  emit(Cue::Splash, before);
}
