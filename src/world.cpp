#include "terrain.hpp"
#include <climits>
#include <utility>
using namespace std;
static unsigned mix2(int x, int z, int seed) {
  unsigned a = x * 374761393u + z * 668265263u + seed * 2654435761u;
  a = (a ^ (a >> 13)) * 1274126177u;
  return a ^ (a >> 16);
}
// Warp the region lattice before blending elevations across its edges.
// The four nearby regions are discoverable even on unfamiliar seeds.
struct Region {
  Biome kind;
  double strength;
};
static Region region(int x, int z, int seed, bool varied) {
  if (abs(x) < 54 && abs(z) < 54)
    return {Biome::Forest, 1};
  double phase = (unsigned(seed) % 1000) * .00628;
  double u = x + 12 * sin(z * .034 + phase) + 4 * sin(z * .071);
  double v = z + 12 * cos(x * .027 - phase) + 4 * sin(x * .066);
  int i = round(u / 160), j = round(v / 160);
  Biome kind = Biome(mix2(i, j, seed ^ 837) % 5);
  if (!i && !j)
    kind = Biome::Forest;
  if (!i && j == -1)
    kind = Biome::Snow;
  if (!i && j == 1)
    kind = Biome::Meadow;
  if (!j && i == 1)
    kind = Biome::Desert;
  if (!j && i == -1)
    kind = Biome::Mountain;
  if (varied && seed != 73 && abs(i) + abs(j) == 1) {
    // Permute all four compass neighbors without losing any nearby biome.
    unsigned order = mix2(73, 19, seed);
    array<Biome, 4> choices{Biome::Desert, Biome::Mountain, Biome::Snow,
                            Biome::Meadow};
    for (unsigned n = 4; n > 1; n--) {
      swap(choices[n - 1], choices[order % n]);
      order /= n;
    }
    kind = choices[i == 1 ? 0 : i == -1 ? 1 : j == -1 ? 2 : 3];
  }
  double t =
      clamp((80 - max(abs(u - 160 * i), abs(v - 160 * j))) / 39., 0., 1.);
  return {kind, t * t * (3 - 2 * t)};
}
double World::channel(double z) const {
  double base = riverCenter(z);
  if (!varied || seed == 73)
    return base;
  double phase = (mix2(11, 5, seed) % 10000) * .0006283185;
  return base +
         clamp((abs(z) - 40.) / 65., 0., 1.) *
             (18 * sin(z * .018 + phase) + 8 * cos(z * .041 + 2 * phase));
}
double World::bank(double x, double z) const {
  return abs(remainder(x - channel(z), 144.)) - riverWidth(z);
}
Biome World::biome(int x, int z) const {
  return biomes ? region(x, z, seed, varied).kind : Biome::Forest;
}
int World::height(int x, int z) const { return int(round(relief(x, z))); }
double World::relief(int x, int z) const {
  auto noise = [&](double s) {
    double a = x / s, b = z / s;
    int i = floor(a), j = floor(b);
    a -= i;
    b -= j;
    auto r = [&](int dx, int dz) {
      return (mix2(i + dx, j + dz, seed) % 1000) / 1000.;
    };
    return lerp(lerp(r(0, 0), r(1, 0), a), lerp(r(0, 1), r(1, 1), a), b);
  };
  double d = clamp((hypot(x, z) - 6) / 24., 0., 1.) *
             clamp((hypot(x + 6, z + 14) - 8) / 15., 0., 1.);
  double ground = 18 + d * (23 * noise(48) + 6 * noise(11) - 12);
  if (biomes) {
    auto [kind, f] = region(x, z, seed, varied);
    if (kind == Biome::Mountain) {
      double ridge = 1 - abs(sin(.052 * x + .021 * z + 1.9 * noise(43)));
      ground = lerp(ground,
                    18 + 17 * noise(37) + 22 * ridge * ridge + 4 * noise(9), f);
    } else if (kind == Biome::Desert) {
      double wave = sin(.19 * x + .068 * z + 4 * noise(36));
      double mesa = clamp((noise(25) - .7) * 10, 0., 1.);
      ground = lerp(ground,
                    15 + 5 * noise(50) + 3 * wave +
                        1.1 * sin(.37 * x + .13 * z) + mesa * 10,
                    f);
    } else if (kind == Biome::Snow)
      ground = lerp(ground, 17 + 12 * noise(55) + 4 * noise(17), f);
    else if (kind == Biome::Meadow)
      ground = lerp(ground, 16 + 6 * noise(72) + 2 * noise(16), f);
  }
  if (!rivers)
    return ground;
  double edge = bank(x + .5, z + .5);
  if (edge < 6) {
    double bed = clamp(16.75 + edge * 1.15, 11., 19.);
    ground = lerp(bed, ground, clamp((edge - 2) / 4., 0., 1.));
  }
  return ground;
}
bool World::swimming(double x, double y, double z) const {
  return rivers && y + .55 < 17 && y > relief(floor(x), floor(z)) - .4 &&
         bank(x, z) < .9;
}
bool World::sheltered(Cell p) {
  for (p[1] += 2; p[1] < WorldHeight; p[1]++)
    if (get(p))
      return true;
  return false;
}
Chunk World::generate(ChunkKey k) const {
  Chunk c{};
  int X = k[0] * ChunkSize, Z = k[1] * ChunkSize;
  auto set = [&](int x, int y, int z, int b) {
    if (x >= 0 && x < ChunkSize && z >= 0 && z < ChunkSize && y >= 0 &&
        y < WorldHeight)
      c[(y * ChunkSize + z) * ChunkSize + x] = b;
  };
  for (int z = 0; z < ChunkSize; z++)
    for (int x = 0; x < ChunkSize; x++) {
      int h = height(X + x, Z + z);
      auto zone = biome(X + x, Z + z);
      bool desert = zone == Biome::Desert;
      int top =
          desert || ((h < 14 || (rivers && bank(X + x + .5, Z + z + .5) < 2)) &&
                     zone != Biome::Snow)
              ? Sand
          : zone == Biome::Mountain && h >= 27 ? Rock
                                               : Grass;
      for (int y = 0; y <= h; y++) {
        if (y > 2 && y < h - 3 &&
            sin(.23 * (X + x) + y * .32) + cos(.19 * (Z + z) - y * .41) > 1.68)
          continue;
        set(x, y, z,
            y == h                              ? top
            : y > h - 3                         ? (desert        ? Sand
                                                   : top == Rock ? Rock
                                                                 : Soil)
            : mix2(X + x, Z + z, seed ^ y) % 29 ? Rock
                                                : IronOre);
      }
    }
  for (int z = -2; z < ChunkSize + 2; z++)
    for (int x = -2; x < ChunkSize + 2; x++) {
      int a = X + x, b = Z + z;
      if (!(a == 4 && b == -5) &&
          (hypot(a, b) < 9 || hypot(a + 6, b + 14) < 9 ||
           mix2(a, b, seed) % 68))
        continue;
      auto zone = biome(a, b);
      if (zone == Biome::Desert ||
          (zone == Biome::Meadow && mix2(a, b, seed ^ 78) % 10))
        continue;
      int h = height(a, b);
      if (zone == Biome::Mountain && h >= 29)
        continue;
      if (h < 15 || (rivers && bank(a, b) < 2))
        continue;
      for (int y = 3; y <= 7; y++)
        for (int i = -2; i <= 2; i++)
          for (int j = -2; j <= 2; j++)
            if (abs(i) + abs(j) <= (8 - y) / 2)
              set(x + i, h + y, z + j, PineLeaves);
      for (int y = 1; y <= 5; y++)
        set(x, h + y, z, Log);
    }
  // Derelict pumping station with a broken roof and striped chimney.
  for (int x = -10; x <= -3; x++)
    for (int z = -18; z <= -12; z++) {
      for (int y = height(x, z); y <= 19; y++)
        set(x - X, y, z - Z, Rock);
      for (int y = 20; y <= 24; y++)
        if (((x == -10 || x == -3 || z == -18 || z == -12) &&
             !(z == -12 && x >= -7 && x <= -6 && y < 23) &&
             !(y == 22 && x % 3)) ||
            (y == 24 && x < -5))
          set(x - X, y, z - Z, Brick);
      if (x <= -9 && z <= -17)
        for (int y = 24; y < 34; y++)
          set(x - X, y, z - Z, y % 4 ? Brick : Rock);
    }
  // Abandoned rail depots repeat on the high side of alternating river valleys.
  if (rivers) {
    int hub = round((X + 8 + 32) / 144.) * 144 - 32;
    int rail = round((Z + 8 + 24) / 112.) * 112 - 24;
    for (int wing : {-1, 1}) {
      int cx = hub + wing * 6, cz = rail + (wing < 0 ? 5 : -4);
      int floorY = height(cx, cz) + 1;
      for (int dx = -4; dx <= 4; dx++)
        for (int dz = -5; dz <= 5; dz++) {
          int x = cx + dx - X, z = cz + dz - Z;
          if (x < 0 || z < 0 || x >= ChunkSize || z >= ChunkSize)
            continue;
          for (int y = height(X + x, Z + z); y <= floorY; y++)
            set(x, y, z, Rock);
          set(x, floorY, z, Plank);
          for (int y = 1; y <= 9; y++) {
            bool wall = abs(dx) == 4 || abs(dz) == 5;
            bool opening = (dz == 5 && abs(dx) <= 1 && y < 4) ||
                           (y == 2 && dx % 3 != 0 && dz % 3 != 0);
            bool roof = y == 5 && dx + dz < 4;
            int b = roof ? Plank : wall && !opening && y < 5 ? Brick : Air;
            if (dx == -3 && dz == -4 && y > 3)
              b = Brick;
            set(x, floorY + y, z, b);
          }
        }
    }
  }
  // Resources sit above soil. Keep the starting trail clear.
  for (int z = 0; z < ChunkSize; z++)
    for (int x = 0; x < ChunkSize; x++) {
      int a = X + x, b = Z + z, h = height(a, b);
      if (c[(h * ChunkSize + z) * ChunkSize + x] != Grass ||
          c[((h + 1) * ChunkSize + z) * ChunkSize + x])
        continue;
      unsigned roll = mix2(a, b, seed ^ 8191);
      if (a == -2 && b == -4)
        set(x, h + 1, z, Pump);
      else if ((a == 2 && b == -3) || (a == 3 && b == -4))
        set(x, h + 1, z, Berry);
      else if (hypot(a, b) > 12 && hypot(a + 6, b + 14) > 8) {
        if (roll % 2800 == 0)
          set(x, h + 1, z, Pump);
        else if (roll % 105 == 0)
          set(x, h + 1, z, Berry);
      }
    }
  return c;
}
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
  if ((b == Pump || isCrop(b)) && c.editCount && edits.contains({x, y - 1, z}))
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
// Sweep each signed normal, merging maximal same-material rectangles.
vector<Quad> mesh(World &w, ChunkKey k) {
  vector<Quad> out;
  Cell base{k[0] * ChunkSize, 0, k[1] * ChunkSize},
      size{ChunkSize, WorldHeight, ChunkSize};
  for (int d = 0; d < 3; d++)
    for (int sign : {1, -1}) {
      int u = (d + 1) % 3, v = (d + 2) % 3, U = size[u], V = size[v];
      int mask[ChunkSize * WorldHeight];
      for (int l = 0; l < size[d]; l++) {
        Cell p = base;
        p[d] += l;
        for (int j = 0; j < V; j++)
          for (int i = 0; i < U; i++) {
            p[u] = base[u] + i;
            p[v] = base[v] + j;
            auto q = p;
            q[d] += sign;
            int b = w.get(p);
            if (!b || isNatural(b) || b == PineLeaves || b == Log ||
                b >= Sprout) {
              mask[j * U + i] = 0;
              continue;
            }
            int neighbor = w.get(q);
            mask[j * U + i] =
                !neighbor || isNatural(neighbor) || neighbor == Log ||
                        neighbor == PineLeaves || neighbor >= Sprout
                    ? b
                    : 0;
          }
        greedyRectangles(mask, U, V, [&](int i, int j, int a, int h, int b) {
          Quad face{base, {}, {}, b, d * 2 + (sign > 0)};
          face.origin[d] += l + (sign > 0);
          face.origin[u] += i;
          face.origin[v] += j;
          face.u[u] = a;
          face.v[v] = h;
          out.push_back(face);
        });
      }
    }
  return out;
}
