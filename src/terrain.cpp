#include "world.hpp"

// Samples live at cell centers. The original discrete save remains the
// authority for signs. Unedited surface samples recover subcell relief.
struct Sample {
  double value;
  int block;
  Cell cell;
};
// Decorations above the original surface should not flatten a hillside
// when harvested. Only a solid terrain fill changes the upper sample.
static bool filled(World &w, Cell p) {
  auto it = w.edits.find(p);
  return it != w.edits.end() && natural(it->second);
}
static Sample sample(World &w, Cell p, double level) {
  int b = w.get(p);
  double sign = natural(b) ? 1. : -1.;
  double d = level + .5 - p[1];
  const bool edited =
      w.edits.contains(p) && (p[1] <= round(level) || natural(b));
  // Soften exposed corners while keeping every excavated sample empty.
  // Uniform faces retain their exact midpoint and edits never change sign.
  if (p[1] > 0 && p[1] < H - 1 && (d >= -.1 || edited)) {
    int neighbors = 0;
    for (int axis = 0; axis < 3; axis++)
      for (int offset : {-1, 1}) {
        auto q = p;
        q[axis] += offset;
        neighbors += natural(w.get(q));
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

// Sort local coordinates to find the same one of six tetrahedra used below.
double density(World &w, Point p, Cell *solid, Cell *empty) {
  Cell c, order{0, 1, 2};
  for (int i = 0; i < 3; i++) {
    c[i] = floor(p[i] - .5);
    p[i] -= c[i] + .5;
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
      c[order[i]]++;
    last = next;
  }
  return sum;
}
static Point crossing(Sample a, Sample b) {
  Point p;
  double t = a.value / (a.value - b.value);
  for (int i = 0; i < 3; i++)
    p[i] = a.cell[i] + .5 + (b.cell[i] - a.cell[i]) * t;
  return p;
}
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
    return;
  int mat = pos[0].block;
  for (int k = 1; k < n; k++)
    if (pos[k].block == Grass)
      mat = Grass;
  auto edge = [&](int a, int b) { return crossing(pos[a], neg[b]); };
  auto emit = [&](Point a, Point b, Point c) {
    // Wind outward, toward the negative side of the field.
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
  if (n == 1)
    emit(edge(0, 0), edge(0, 1), edge(0, 2));
  else if (n == 3)
    emit(edge(0, 0), edge(1, 0), edge(2, 0));
  else {
    emit(edge(0, 0), edge(1, 0), edge(1, 1));
    emit(edge(0, 0), edge(1, 1), edge(0, 1));
  }
}
vector<Triangle> surface(World &w, Key k) {
  constexpr int S = N + 1;
  vector<Sample> grid(S * S * (H + 1));
  auto at = [&](int x, int y, int z) -> Sample & {
    return grid[(x * S + z) * (H + 1) + y];
  };
  for (int x = 0; x < S; x++)
    for (int z = 0; z < S; z++) {
      int X = x + k[0] * N, Z = z + k[1] * N;
      double level = w.relief(X, Z);
      for (int y = 0; y <= H; y++)
        at(x, y, z) = sample(w, {X, y, Z}, level);
    }
  vector<Triangle> out;
  for (int x = 0; x < N; x++)
    for (int z = 0; z < N; z++)
      for (int y = 0; y < H; y++) {
        Sample cube[8];
        int count = 0;
        for (int i = 0; i < 8; i++) {
          cube[i] = at(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2));
          count += cube[i].value > 0;
        }
        if (!count || count == 8)
          continue;
        Cell order{0, 1, 2};
        do {
          polygonize(cube, order, out);
        } while (next_permutation(order.begin(), order.end()));
      }
  return out;
}
