// ===========================================================================
//  world.cpp  —  block storage: reading and changing blocks
// ===========================================================================
//  See "Block storage" in world.hpp. Generation is in worldgen.cpp.
#include "world/terrain.hpp"
#include <climits>
#include <utility>
using namespace std;

// Index of cell (x, y, z) inside its chunk's block array.
static int blockIndex(int x, int y, int z) {
  // x & (ChunkSize - 1) is x's position inside its chunk (0..15). Unlike
  // x % ChunkSize it is never negative, because ChunkSize is a power of two.
  int lx = x & (ChunkSize - 1), lz = z & (ChunkSize - 1);
  return (y * ChunkSize + lz) * ChunkSize + lx;
}
World::LoadedChunk &World::load(ChunkKey k) {
  if (last.chunk && last.key == k)
    return *last.chunk;
  auto [it, fresh] = chunks.try_emplace(k);
  LoadedChunk &c = it->second;
  if (fresh) {
    c.blocks = generate(k);
    int X = k[0] * ChunkSize, Z = k[1] * ChunkSize;
    for (int z = 0; z < ChunkSize; z++)
      for (int x = 0; x < ChunkSize; x++)
        c.relief[z * ChunkSize + x] = relief(X + x, Z + z);
    // Count existing edits in this chunk. `edits` is sorted by x first, so
    // the chunk's x range is one contiguous run of the map.
    for (auto e = edits.lower_bound({X, INT_MIN, INT_MIN});
         e != edits.end() && e->first[0] < X + ChunkSize; ++e)
      c.editCount += e->first[2] >= Z && e->first[2] < Z + ChunkSize;
  }
  last = {};
  last.key = k;
  last.chunk = &c;
  return c;
}
int World::get(Cell p) {
  auto [x, y, z] = p;
  if (y < 0)
    return Rock;
  if (y >= WorldHeight)
    return Air;
  LoadedChunk &c = load(chunkOf(p));
  if (c.editCount)
    if (auto it = edits.find(p); it != edits.end())
      return it->second;
  int b = c.blocks[blockIndex(x, y, z)];
  // Keep older excavations clear of newly generated resources.
  if ((b == Pump || isCrop(b) || isLitter(b)) && c.editCount &&
      edits.contains({x, y - 1, z}))
    return Air;
  return b;
}
double World::groundLevel(int x, int z) {
  return load(chunkOf({x, 0, z}))
      .relief[(z & (ChunkSize - 1)) * ChunkSize + (x & (ChunkSize - 1))];
}
bool World::isEdited(Cell p) {
  return load(chunkOf(p)).editCount && edits.contains(p);
}
// Load the chunk *before* changing `edits`: loading counts the edits that
// already exist, and the count must not include this change twice.
void World::setEdit(Cell p, int b) {
  LoadedChunk &c = load(chunkOf(p));
  if (edits.insert_or_assign(p, b).second) // true if p was not edited before
    c.editCount++;
}
void World::clearEdit(Cell p) {
  LoadedChunk &c = load(chunkOf(p));
  if (edits.erase(p))
    c.editCount--;
}
void World::put(Cell p, int b) {
  int old = get(p);
  erase_if(impacts, [&](const Impact &m) { return m.cell == p; });
  if (machines.contains(p)) {
    for (auto &[other, m] : machines)
      if (auto it = find(m.sources.begin(), m.sources.end(), p);
          it != m.sources.end()) {
        m.unplug(it - m.sources.begin());
        if (m.sources.empty())
          m.enabled = true;
        machineChanges.insert(other);
      }
  }
  if (isMachine(b)) {
    machines[p] = Machine{b};
    machineChanges.insert(p);
  } else if (machines.erase(p))
    machineChanges.insert(p);
  setEdit(p, b);
  pendingEdits[p] = b;
  if (b == Growing || b == Sprout)
    growing.insert(p);
  else
    growing.erase(p);
  // Water nearby may now flow differently (water.cpp).
  fluidQueue.insert(p);
  for (int d = 0; d < 6; d++) {
    Cell n = p;
    n[d / 2] += d % 2 ? 1 : -1;
    fluidQueue.insert(n);
  }
  // Water has its own mesh, and a neighbouring chunk's water may show a
  // side against this cell.
  for (int i = -1; i <= 1; i++)
    for (int j = -1; j <= 1; j++)
      staleWater.insert(chunkOf({p[0] + i, p[1], p[2] + j}));
  // Water moving in or out of an empty cell changes nothing else; any other
  // change can reshape the smooth terrain up to two cells away.
  bool fluidOnly = (old == Air || isFluid(old)) && (b == Air || isFluid(b));
  if (!fluidOnly)
    for (int i = -2; i <= 2; i++)
      for (int j = -2; j <= 2; j++)
        staleChunks.insert(chunkOf({p[0] + i, p[1], p[2] + j}));
}
void World::unloadFarChunks(const vector<ChunkKey> &centers, int r) {
  erase_if(chunks, [&](auto &e) {
    for (auto c : centers)
      if (abs(e.first[0] - c[0]) <= r && abs(e.first[1] - c[1]) <= r)
        return false;
    return true;
  });
  last = {}; // the remembered chunk may have been freed
}
