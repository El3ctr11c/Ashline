// ===========================================================================
//  blockmesh.cpp  —  greedy meshing of building blocks
// ===========================================================================
//  A face is drawn only where a block touches air (or a see-through block),
//  and neighbouring faces of the same block type are merged into large
//  rectangles, so a brick wall becomes a handful of quads instead of
//  thousands.
#include "blockmesh.hpp"
using namespace std;

// Greedy meshing.
// `mask` is a U x V grid of material ids where 0 means "no face". Each run
// of equal ids grows right as far as it can, then down while every row
// matches, and becomes one rectangle: emit(i, j, width, height, id).
// Fewer, larger rectangles mean fewer vertices for the GPU. The mask is
// cleared as it is consumed.
template <class Emit>
static void greedyRectangles(int *mask, int U, int V, Emit emit) {
  for (int j = 0; j < V; j++)
    for (int i = 0; i < U; i++) {
      int b = mask[j * U + i];
      if (!b)
        continue;
      int width = 1, height = 1;
      while (i + width < U && mask[j * U + i + width] == b)
        width++;
      for (; j + height < V; height++) {
        int n = 0;
        while (n < width && mask[(j + height) * U + i + n] == b)
          n++;
        if (n < width)
          break;
      }
      for (int n = 0; n < height; n++)
        std::fill_n(mask + (j + n) * U + i, width, 0);
      emit(i, j, width, height, b);
    }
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
