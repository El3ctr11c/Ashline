// ===========================================================================
//  chunks.cpp  —  turning world chunks into drawable meshes
// ===========================================================================
//  Each chunk is drawn from one OpenGL "display list": a recording of draw
//  calls that the driver keeps on the GPU. Recording is slow, replaying is
//  fast, so we only re-record a chunk when it changes (World::staleChunks)
//  or comes into view, and at most a few per frame to avoid stutter.
//
//  A chunk's list holds three kinds of geometry:
//    * buildings: grid-snapped cubes from mesh()      (blockmesh.cpp)
//    * terrain:   smooth triangles from surface()         (terrain.cpp)
//    * plants:    trees, crops, pumps and grass tufts     (below)
#include "blockmesh.hpp"
#include "profile.hpp"
#include "render_parts.hpp"
#include "terrain.hpp"
#include <SDL3/SDL_timer.h>
#include <random>
using namespace std;

static GLuint tex[Count]; // one texture per block id (+ finishes)

static void upload(int b, const unsigned char *pix) {
  glBindTexture(GL_TEXTURE_2D, tex[b]);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 16, 16, 0, GL_RGB, GL_UNSIGNED_BYTE,
               pix);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

// One texel (x, y) of the 16x16 texture for one of the newer blocks.
static void pattern(int b, int x, int y, mt19937 &rng, unsigned char *out) {
  float f = .86 + (rng() % 28) * .01; // speckle every texel a little
  int c = 0;
  switch (b) {
  case Coal: // rock with black lumps
    c = rng() % 3 ? 0x92918a : 0x2b2a2c;
    break;
  case Copper: // rock with orange-green flecks
    c = rng() % 3 ? 0x92918a : rng() % 2 ? 0xc9773d : 0x5fa58a;
    break;
  case Cobble: { // rounded stones with dark mortar
    int cx = (x + (y / 5) * 3) % 6, cy = y % 5;
    c = cx == 0 || cy == 0 ? 0x4d4b48 : 0x8c8a84;
    f *= .9 + .1 * ((x * 7 + y * 3) % 5) / 4;
    break;
  }
  case StoneBrick: // large cut blocks
    c = y % 8 == 0 || (x + (y / 8) * 8) % 16 == 0 ? 0x5c5a55 : 0xa5a39b;
    break;
  case Timber: // dark vertical boards
    c = x % 8 == 0 ? 0x2a1b14 : 0x4e3425;
    f *= .9 + .1 * sin(y * 1.7 + x);
    break;
  case Thatch: // straw in horizontal bands
    c = y % 4 == 0 ? 0x8e6f34 : 0xd2b062;
    f *= .85 + .15 * sin(x * 2.3 + y);
    break;
  case Plaster: // off-white, nearly flat
    c = 0xe6ded0;
    f = .94 + (rng() % 7) * .01;
    break;
  }
  for (int i = 0; i < 3; i++)
    out[i] = min(255.f, ((c >> (16 - i * 8)) & 255) * f);
}

static void textures() {
  mt19937 rng(13);
  glGenTextures(Count, tex);
  for (int b = 1; b <= winterPine; b++) {
    unsigned char pix[16 * 16 * 3];
    for (int y = 0; y < 16; y++)
      for (int x = 0; x < 16; x++) {
        int c = palette[b];
        float f = .84 + (rng() % 35) * .01;
        if (b == winterPine && y < 5 + int(rng() % 6))
          c = 0x365953;
        if (b == frost)
          f = .93 + (rng() % 13) * .01;
        if (b == Brick && (y % 4 == 0 || (x + (y / 4 % 2) * 4) % 8 == 0))
          c = 0x513d35;
        if (b == Plank && y % 4 == 0)
          f *= .53;
        if (b == Log)
          f *= .84 + .16 * sin(x * 2.);
        if (b == IronOre && rng() % 3)
          c = 0x555352;
        if (b == PineLeaves && rng() % 4 == 0)
          f *= .58;
        for (int i = 0; i < 3; i++)
          pix[3 * (16 * y + x) + i] =
              min(255.f, ((c >> (16 - i * 8)) & 255) * f);
      }
    upload(b, pix);
  }
  // Blocks added later have ids after the machines; each gets a pattern.
  for (int b = Coal; b <= Plaster; b++) {
    unsigned char pix[16 * 16 * 3];
    for (int y = 0; y < 16; y++)
      for (int x = 0; x < 16; x++)
        pattern(b, x, y, rng, pix + 3 * (16 * y + x));
    upload(b, pix);
  }
}
static void landscape(World &w, ChunkKey k) {
  auto faces = [&] {
    PROFILE("    surface() triangles");
    return surface(w, k);
  }();
  if (w.biomes)
    for (auto &t : faces) {
      if (t.material != Grass && t.material != Rock && t.material != Soil)
        continue;
      int x = floor(t.a[0]), z = floor(t.a[2]);
      auto zone = w.biome(x, z);
      if ((zone == Biome::Snow && t.a[1] >= w.height(x, z) - 1) ||
          (zone == Biome::Mountain && (t.a[1] + t.b[1] + t.c[1]) / 3 >= 38 &&
           t.a[1] >= w.height(x, z) - 3))
        t.material = frost;
      else if (zone == Biome::Meadow && t.material == Grass)
        t.material = pasture;
    }
  sort(faces.begin(), faces.end(),
       [](auto &a, auto &b) { return a.material < b.material; });
  int prev = 0;
  for (auto &t : faces) {
    if (prev != t.material) {
      if (prev)
        glEnd();
      prev = t.material;
      glBindTexture(GL_TEXTURE_2D, tex[prev]);
      glBegin(GL_TRIANGLES);
    }
    Point n;
    double len = 0;
    for (int i = 0; i < 3; i++) {
      int u = (i + 1) % 3, v = (i + 2) % 3;
      n[i] = (t.b[u] - t.a[u]) * (t.c[v] - t.a[v]) -
             (t.b[v] - t.a[v]) * (t.c[u] - t.a[u]);
      len += n[i] * n[i];
    }
    for (auto &v : n)
      v /= sqrt(len);
    int d = abs(n[0]) > abs(n[2]) ? 0 : 2;
    if (abs(n[1]) > abs(n[d]))
      d = 1;
    float shade = .64 + .29 * n[1] + .19 * n[0] + .13 * n[2];
    for (auto &p : {t.a, t.b, t.c}) {
      float variation = .94 + .075 * sin(.59 * p[0] + .33 * p[2]) +
                        .065 * cos(.82 * p[2] - .25 * p[0]);
      float grass =
          t.material == Grass ? clamp((.75 - n[1]) * 1.35, 0., 1.) : 0;
      float v = shade * variation;
      glColor3f(v * (1 + .14 * grass), v * (1 - .23 * grass),
                v * (1 - .29 * grass));
      glTexCoord2d(p[d == 0 ? 2 : 0] * .63, p[d == 1 ? 2 : 1] * .63);
      glVertex3dv(p.data());
    }
  }
  if (prev)
    glEnd();
}
static void prop(double x, double y, double z, int b) {
  glPushMatrix();
  glTranslated(x + .5, y, z + .5);
  glDisable(GL_TEXTURE_2D);
  if (b == Pump) {
    auto tube = [](double y, double r, double h, int c) {
      glBegin(GL_QUADS);
      for (int i = 0; i < 10; i++) {
        color(c, .78 + .22 * cos(i * .628 - .8));
        for (int j = 0; j < 4; j++) {
          double a = (i + (j == 1 || j == 2)) * .62831853;
          glVertex3d(r * cos(a), y + (j >= 2 ? h : 0), r * sin(a));
        }
      }
      glEnd();
      color(c);
      glBegin(GL_POLYGON);
      for (int i = 0; i < 10; i++)
        glVertex3d(r * cos(i * .62831853), y + h, r * sin(i * .62831853));
      glEnd();
    };
    tube(-.38, .4, .51, 0x444849);
    tube(.13, .28, .09, 0x9b6b40);
    tube(.22, .17, .72, 0x228599);
    tube(.42, .19, .09, 0x70def4);
    tube(.88, .23, .12, 0x203b43);
    tube(1, .10, .14, 0xb77d43);
    glPushMatrix();
    glTranslated(0, .72, 0);
    glRotated(90, 1, 0, 0);
    tube(0, .08, .4, 0x99744e);
    glPopMatrix();
    glPushMatrix();
    glTranslated(0, .58, .4);
    tube(0, .09, .2, 0x393b34);
    glPopMatrix();
    glPushMatrix();
    glTranslated(0, 1.14, 0);
    glRotated(77, 0, 0, 1);
    tube(-.22, .048, .73, 0x463a33);
    tube(.31, .061, .29, 0xec9b43);
    glPopMatrix();
  } else if (isLitter(b)) {
    // A few sticks or pebbles, scattered differently in every cell.
    unsigned seed = unsigned(x) * 73856093u ^ unsigned(z) * 19349663u;
    auto roll = [&](int n) {
      return int((seed = seed * 1664525u + 1013904223u) >> 8) % n;
    };
    for (int i = 0; i < (b == Sticks ? 3 : 4); i++) {
      double ox = (roll(60) - 30) * .01, oz = (roll(60) - 30) * .01;
      glPushMatrix();
      glTranslated(ox, 0, oz);
      glRotated(roll(180), 0, 1, 0);
      if (b == Sticks) {
        glRotated(roll(8) - 4, 1, 0, 0); // not quite flat
        part(0, 0, 0, .05, .05, .45 + roll(30) * .01,
             roll(2) ? 0x6b4a2e : 0x83603a);
      } else {
        double size = .09 + roll(8) * .015;
        part(0, -.02, 0, size * 1.3, size * .7, size,
             roll(2) ? 0x8d8b84 : 0x6f6d68);
      }
      glPopMatrix();
    }
  } else {
    double scale = b == Sprout ? .39 : b == Growing ? .72 : 1;
    glScaled(scale, scale, scale);
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < 26; i++) {
      double a = i * 2.4, r = .26 + .17 * cos(i * .78), dx = cos(a),
             dz = sin(a);
      double h = .78 - r + .1 * sin(i * 3.);
      for (int sign : {-1, 1}) {
        color(0x244537);
        glVertex3d(0, -.15, 0);
        color(sign > 0 ? 0x759547 : 0x466435);
        glVertex3d(r * dx - sign * .18 * dz, h, r * dz + sign * .18 * dx);
        color(0x92ae55);
        glVertex3d(1.3 * r * dx, h + .22, 1.3 * r * dz);
      }
      if (b != Berry || i % 2)
        continue;
      for (int j = 0; j < 5; j++)
        for (int t : {-1, 1}) {
          color(t > 0 ? 0xff573a : 0xb22b21);
          glVertex3d(dx * r, h + .14 + t * .08, dz * r);
          for (int k : {j, j + 1})
            glVertex3d(dx * r + .072 * cos(k * 1.2566), h + .14,
                       dz * r + .072 * sin(k * 1.2566));
        }
    }
    glEnd();
  }
  glEnable(GL_TEXTURE_2D);
  glPopMatrix();
}

// Tapered, uneven conifer boughs and bark, built from the saved tree cells.
static void vegetation(World &w, ChunkKey k) {
  for (int x = ChunkSize * k[0]; x < ChunkSize * (k[0] + 1); x++)
    for (int z = ChunkSize * k[1]; z < ChunkSize * (k[1] + 1); z++) {
      for (int y = 1; y < WorldHeight; y++) {
        int b = w.get({x, y, z});
        if (isCrop(b) || b == Pump || isLitter(b)) {
          double floorY = y;
          for (int i = 0; i < 5; i++)
            floorY += clamp(density(w, {x + .5, floorY, z + .5}), -.25, .25);
          prop(x, floorY, z, b);
        }
        if (b != Log && b != PineLeaves)
          continue;
        bool pine = b == PineLeaves;
        double r = pine ? .91 : .33;
        bool snowy = pine && w.snowy(x, z, y);
        glBindTexture(GL_TEXTURE_2D, tex[snowy ? winterPine : b]);
        glBegin(GL_QUADS);
        for (int i = 0; i < 8; i++) {
          double a = i * .785398163;
          color(0xffffff, .78 + .21 * cos(a - .6));
          for (int j = 0; j < 4; j++) {
            int side = i + (j == 1 || j == 2), top = j >= 2;
            double angle = side * .785398163,
                   noise = sin(13 * x + 5 * y + 7 * z + angle * 3);
            double radius = r * (pine ? (top ? .018 : 1 + .22 * noise) : 1);
            glTexCoord2d(side * .33, top);
            glVertex3d(x + .5 + radius * cos(angle),
                       y + (pine ? (top ? 1.65 : -.37 + .24 * noise) : top),
                       z + .5 + radius * sin(angle));
          }
        }
        glEnd();
        if (!pine)
          for (int top : {0, 1}) {
            glBegin(GL_TRIANGLE_FAN);
            for (int i = 0; i < 8; i++) {
              double a = i * .785398163;
              glTexCoord2d(.5 + .5 * cos(a), .5 + .5 * sin(a));
              glVertex3d(x + .5 + r * cos(a), y + top, z + .5 + r * sin(a));
            }
            glEnd();
          }
      }
    }
  glDisable(GL_TEXTURE_2D);
  mt19937 rng((unsigned)k[0] * 7757u + (unsigned)k[1] * 449u);
  glBegin(GL_TRIANGLES);
  for (int i = 0; i < 290; i++) {
    double x = k[0] * ChunkSize + (rng() % 1600) * .01,
           z = k[1] * ChunkSize + (rng() % 1600) * .01;
    int h = w.height(floor(x), floor(z));
    if (w.get({int(floor(x)), h, int(floor(z))}) != Grass)
      continue;
    double y = w.relief(floor(x), floor(z)) + 1;
    for (int j = 0; j < 5; j++)
      y += clamp(density(w, {x, y, z}), -.25, .25);
    if (abs(density(w, {x, y, z})) > .025)
      continue;
    for (int j = 0; j < 6; j++) {
      double a = j * 2.4, dx = cos(a), dz = sin(a), r = (rng() % 100) * .0014;
      color(0x474926);
      glVertex3d(x + dx * r - .03 * dz, y - .05, z + dz * r + .03 * dx);
      glVertex3d(x + dx * r + .03 * dz, y - .05, z + dz * r - .03 * dx);
      color(i % 4 ? 0xa3a55a : 0xc5ac60);
      glVertex3d(x + dx * (r + .08), y + .08 + (rng() % 100) * .002,
                 z + dz * (r + .08));
    }
  }
  glEnd();
  glEnable(GL_TEXTURE_2D);
}

static GLuint compileChunk(World &w, ChunkKey k) {
  PROFILE("chunk compile (total)");
  auto quads = [&] {
    PROFILE("  mesh() blocks");
    return mesh(w, k);
  }();
  sort(quads.begin(), quads.end(),
       [](auto &a, auto &b) { return a.block < b.block; });
  GLuint id = glGenLists(1);
  glNewList(id, GL_COMPILE);
  int prev = 0;
  for (auto &q : quads) {
    if (q.block != prev) {
      if (prev)
        glEnd();
      prev = q.block;
      glBindTexture(GL_TEXTURE_2D, tex[prev]);
      glBegin(GL_QUADS);
    }
    float shade[] = {.68, .87, .45, 1, .63, .79};
    color(0xffffff, shade[q.side]);
    for (int i = 0; i < 4; i++) {
      int a = i == 1 || i == 2, b = i >= 2;
      Cell p = q.origin;
      for (int j = 0; j < 3; j++)
        p[j] += a * q.u[j] + b * q.v[j];
      glTexCoord2i(p[q.side / 2 == 0 ? 2 : 0], p[q.side / 2 == 1 ? 2 : 1]);
      glVertex3iv(p.data());
    }
  }
  if (prev)
    glEnd();
  {
    PROFILE("  landscape (terrain)");
    landscape(w, k);
  }
  {
    PROFILE("  vegetation");
    vegetation(w, k);
  }
  glEndList();
  return id;
}

// --- The chunk cache ---------------------------------------------------------

static map<ChunkKey, GLuint> lists; // compiled display list per chunk

// Building one chunk's model takes a few milliseconds, and a frame at 60 fps
// has under 17 ms in total. So chunks are built a few per frame until this
// much time is used, instead of all at once (which causes a visible hitch
// whenever the player crosses into a new chunk and a whole row appears).
constexpr double ChunkBuildBudgetMs = 4;

static double millisecondsSince(Uint64 start) {
  return (SDL_GetPerformanceCounter() - start) * 1000. /
         SDL_GetPerformanceFrequency();
}

void updateChunks(World &w, ChunkKey center, bool reset) {
  if (!tex[1])
    textures(); // first frame: needs an OpenGL context, so not done earlier
  if (reset) {
    for (auto &[key, list] : lists)
      glDeleteLists(list, 1);
    lists.clear();
  }
  auto inView = [&](ChunkKey k) {
    return abs(k[0] - center[0]) <= ViewChunks &&
           abs(k[1] - center[1]) <= ViewChunks;
  };
  // Forget chunks that are now out of range.
  erase_if(lists, [&](auto &e) {
    if (inView(e.first))
      return false;
    glDeleteLists(e.second, 1);
    return true;
  });
  Uint64 start = SDL_GetPerformanceCounter();
  // Rebuild chunks the player just changed right away, replacing the old
  // model in place, so a placed or mined block never leaves a gap.
  for (ChunkKey k : w.staleChunks)
    if (auto it = lists.find(k); it != lists.end()) {
      glDeleteLists(it->second, 1);
      it->second = compileChunk(w, k);
    }
  w.staleChunks.clear();
  w.unloadFarChunks(center, ViewChunks + 1);
  // Then build missing chunks, nearest rings first, until the budget is
  // spent. At least one is built per frame so the world always fills in.
  bool builtOne = false;
  for (int r = 0; r <= ViewChunks; r++)
    for (int i = -r; i <= r; i++)
      for (int j = -r; j <= r; j++) {
        if (max(abs(i), abs(j)) != r)
          continue; // only this ring's edge; inner rings were done already
        ChunkKey k{center[0] + i, center[1] + j};
        if (lists.contains(k))
          continue;
        if (builtOne && millisecondsSince(start) > ChunkBuildBudgetMs)
          return;
        lists[k] = compileChunk(w, k);
        builtOne = true;
      }
}

void drawChunks() {
  for (auto &[k, list] : lists)
    glCallList(list);
}
