// ===========================================================================
//  terrain.cpp  —  density field and marching tetrahedra
// ===========================================================================
//  Read terrain.hpp first for the big picture. This file has two parts:
//
//    Part 1  The density field: one value per cell centre + interpolation.
//    Part 2  surface(): turning the field into triangles for one chunk.
// ===========================================================================
#include "terrain.hpp"
using namespace std;

// ===========================================================================
//  Part 1: the density field
// ===========================================================================

// One field value, taken at the centre of `cell`.
struct Sample {
  double value; // > 0 solid ground, <= 0 air
  int block;    // the cell's block id (picks the triangle's material)
  Cell cell;
};

// Was this cell filled back in with natural terrain by a player?
static bool filled(World &w, Cell p) {
  auto it = w.edits.find(p);
  return it != w.edits.end() && isNatural(it->second);
}

// The field value at the centre of cell p. `level` is World::relief() for
// p's column: the generator's smooth, non-integer ground height.
//
//  * Untouched ground near the surface uses the real distance from the cell
//    centre to `level + 1` (the top of the ground). A hill rising 0.3 m per
//    cell therefore gets a 0.3 m slope instead of a 1 m step.
//  * Cells a player edited, and exposed corners, use a fixed +-0.5, nudged
//    by how many of the six neighbours are solid. That rounds off sharp
//    edges but keeps the sign right: a mined cell is always empty at its
//    centre and a placed cell is always solid.
static Sample sample(World &w, Cell p, double level) {
  int b = w.get(p);
  double sign = isNatural(b) ? 1. : -1.;
  double d = level + .5 - p[1]; // > 0 when the centre is below the surface
  const bool edited =
      w.edits.contains(p) && (p[1] <= round(level) || isNatural(b));
  if (p[1] > 0 && p[1] < WorldHeight - 1 && (d >= -.1 || edited)) {
    int neighbors = 0;
    for (int axis = 0; axis < 3; axis++)
      for (int offset : {-1, 1}) {
        auto q = p;
        q[axis] += offset;
        neighbors += isNatural(w.get(q));
      }
    if (neighbors >= 2 && neighbors <= 4 &&
        (abs(d) > 2.95 || edited ||
         w.edits.contains({p[0], int(round(level)), p[2]})))
      return {sign * .5 + (neighbors - 3) * .29, b, p};
  }
  if (abs(d) < 2.95 && sign * d >= 0 && !edited) {
    int h = round(level);
    if (!w.edits.contains({p[0], h, p[2]}) && !filled(w, {p[0], h + 1, p[2]}))
      return {sign * max(.025, abs(d)), b, p};
  }
  return {sign * .5, b, p};
}

// Eight neighbouring cell centres form a "sample cube". To blend inside it we
// split the cube into six tetrahedra (the Kuhn / Freudenthal split): sorting
// the three local coordinates from largest to smallest picks the
// tetrahedron, and its corners are reached by stepping from corner (0,0,0)
// one axis at a time, in that order. The four weights add up to 1.
//
// Tetrahedra instead of trilinear blending keep the field exactly linear
// inside each piece. That makes the zero crossing easy to solve for, and two
// chunks sharing a cube face always produce the same edge.
double density(World &w, Point p, Cell *solid, Cell *empty) {
  Cell c, order{0, 1, 2};
  for (int i = 0; i < 3; i++) {
    c[i] = floor(p[i] - .5);  // cube's lowest corner (a cell)
    p[i] -= c[i] + .5;        // p is now local, each axis in [0, 1)
  }
  sort(order.begin(), order.end(), [&](int a, int b) { return p[a] > p[b]; });
  double last = 1, sum = 0, bestIn = -1, bestOut = -1;
  for (int i = 0; i < 4; i++) {
    double next = i == 3 ? 0 : p[order[i]], weight = last - next;
    auto s = sample(w, c, w.relief(c[0], c[2]));
    sum += weight * s.value;
    if (s.value > 0 && solid && weight > bestIn) {
      *solid = c;
      bestIn = weight;
    }
    if (s.value < 0 && empty && weight > bestOut) {
      *empty = c;
      bestOut = weight;
    }
    if (i < 3)
      c[order[i]]++; // step to the next corner of the tetrahedron
    last = next;
  }
  return sum;
}

// ===========================================================================
//  Part 2: marching tetrahedra
// ===========================================================================
//
//  For every sample cube that has both solid and empty corners, we look at
//  each of its six tetrahedra. Along every tetrahedron edge that joins a
//  solid corner to an empty one the field crosses zero, and since the field
//  is linear along that edge we can find the exact point. Connecting those
//  points gives one triangle (1 or 3 solid corners) or two (2 solid).

// Where the field crosses zero between a solid sample and an empty sample.
static Point crossing(Sample a, Sample b) {
  Point p;
  double t = a.value / (a.value - b.value);
  for (int i = 0; i < 3; i++)
    p[i] = a.cell[i] + .5 + (b.cell[i] - a.cell[i]) * t;
  return p;
}

// Triangulates one tetrahedron of `cube`. Cube corners are numbered by bits:
// x = bit 0, y = bit 1, z = bit 2. `order` lists the axes in stepping order,
// so the tetrahedron's corners are 0, i, j and 7.
static void polygonize(const Sample *cube, Cell order, vector<Triangle> &out) {
  int i = 1 << order[0], j = i | (1 << order[1]);
  Sample pos[4], neg[4];
  int n = 0, m = 0;
  for (int index : {0, i, j, 7}) {
    auto s = cube[index];
    if (s.value > 0)
      pos[n++] = s;
    else
      neg[m++] = s;
  }
  if (!n || !m)
    return; // entirely inside or entirely outside: no surface here
  int mat = pos[0].block;
  for (int k = 1; k < n; k++)
    if (pos[k].block == Grass)
      mat = Grass; // grass wins so hill tops stay green
  auto edge = [&](int a, int b) { return crossing(pos[a], neg[b]); };
  auto emit = [&](Point a, Point b, Point c) {
    // Make the triangle face the air: flip it if its normal points toward
    // the solid side.
    double dot = 0;
    for (int d = 0; d < 3; d++) {
      int u = (d + 1) % 3, v = (d + 2) % 3;
      dot += ((b[u] - a[u]) * (c[v] - a[v]) - (b[v] - a[v]) * (c[u] - a[u])) *
             (neg[0].cell[d] - pos[0].cell[d]);
    }
    if (dot < 0)
      swap(b, c);
    out.push_back({a, b, c, mat});
  };
  if (n == 1) // one solid corner: cut off a small triangle around it
    emit(edge(0, 0), edge(0, 1), edge(0, 2));
  else if (n == 3) // one empty corner: same, seen from the other side
    emit(edge(0, 0), edge(1, 0), edge(2, 0));
  else { // two and two: the cut is a quadrilateral, so two triangles
    emit(edge(0, 0), edge(1, 0), edge(1, 1));
    emit(edge(0, 0), edge(1, 1), edge(0, 1));
  }
}

vector<Triangle> surface(World &w, ChunkKey k) {
  // Sample the field once per cell centre: the chunk's 16 x 16 columns plus
  // one extra column on the +x and +z sides, so the last cubes are complete.
  // Each cube belongs to the chunk that owns its lowest corner, so
  // neighbouring chunks never draw the same triangle twice.
  constexpr int S = ChunkSize + 1;
  vector<Sample> grid(S * S * (WorldHeight + 1));
  auto at = [&](int x, int y, int z) -> Sample & {
    return grid[(x * S + z) * (WorldHeight + 1) + y];
  };
  for (int x = 0; x < S; x++)
    for (int z = 0; z < S; z++) {
      int X = x + k[0] * ChunkSize, Z = z + k[1] * ChunkSize;
      double level = w.relief(X, Z);
      for (int y = 0; y <= WorldHeight; y++)
        at(x, y, z) = sample(w, {X, y, Z}, level);
    }
  vector<Triangle> out;
  for (int x = 0; x < ChunkSize; x++)
    for (int z = 0; z < ChunkSize; z++)
      for (int y = 0; y < WorldHeight; y++) {
        Sample cube[8];
        int count = 0;
        for (int i = 0; i < 8; i++) {
          cube[i] = at(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2));
          count += cube[i].value > 0;
        }
        if (!count || count == 8)
          continue; // the surface does not pass through this cube
        // Visit all six tetrahedra: one per ordering of the three axes.
        Cell order{0, 1, 2};
        do {
          polygonize(cube, order, out);
        } while (next_permutation(order.begin(), order.end()));
      }
  return out;
}
