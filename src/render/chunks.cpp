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
#include "client/profile.hpp"
#include "render/render_parts.hpp"
#include "world/blockmesh.hpp"
#include "world/terrain.hpp"
#include <SDL3/SDL_timer.h>
#include <random>
using namespace std;

static GLuint tex[TextureSlots]; // one texture per block id (+ finishes)

static void upload(int b, const unsigned char *pix) {
  glBindTexture(GL_TEXTURE_2D, tex[b]);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 16, 16, 0, GL_RGB, GL_UNSIGNED_BYTE,
               pix);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

GLuint blockTexture(int b) {
  // Generated texture names also include unpainted items and terrain finishes.
  return (b >= Soil && b <= Sand) || (b >= Coal && b <= Plaster) ||
                 (b >= Redwood && b <= Sandbag) || (b >= Hull && b <= RedCanvas)
             ? tex[b]
             : 0;
}

// Paints every block's pixel-art texture (textures.cpp) and uploads it.
static void textures() {
  glGenTextures(TextureSlots, tex);
  unsigned char pix[16 * 16 * 3];
  for (int b = 1; b <= winterPine; b++) {
    paintBlockTexture(b, pix);
    upload(b, pix);
  }
  for (int b : {int(Redwood), int(MossStone), int(SequoiaLeaves), int(Concrete),
                int(Asphalt), int(CharredLog), int(Sandbag), int(Hull),
                int(Grating), int(CanvasSkin), int(RedCanvas), int(Water),
                redwoodEnd, dryGrass, bogGrass, scorched}) {
    paintBlockTexture(b, pix);
    upload(b, pix);
  }
  for (int b = Coal; b <= Plaster; b++) {
    paintBlockTexture(b, pix);
    upload(b, pix);
  }
}
// Is the ground at column (x, z) burnt black? In older burnt forests all of
// it is; from terrain 13 the burn breaks into patches toward the edge of
// the forest, giving way to grass. `cache` keeps each column's answer for
// one chunk (working out the burn is slow).
static bool charred(World &w, int x, int z, map<pair<int, int>, bool> &cache) {
  auto [it, fresh] = cache.try_emplace({x, z});
  if (fresh) {
    double burn = w.scorch(x, z);
    // Soft patches about 15-30 m across.
    double patch =
        .5 + .25 * sin(x * .21 + z * .13) + .25 * sin(z * .17 - x * .09 + 1.3);
    it->second = burn > 0 && burn * 1.3 > patch;
  }
  return it->second;
}

static void landscape(World &w, ChunkKey k) {
  map<pair<int, int>, bool> burnt;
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
      else if ((zone == Biome::Meadow || zone == Biome::Wildflowers) &&
               t.material == Grass)
        t.material = pasture;
      else if (zone == Biome::Savanna && t.material == Grass)
        t.material = dryGrass;
      else if (zone == Biome::Marsh && t.material == Grass)
        t.material = bogGrass;
      else if (zone == Biome::Burnt && t.material == Grass &&
               charred(w, x, z, burnt))
        t.material = scorched;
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
    // The light (Atmosphere::lightScene) shades by this normal; the baked
    // shade only darkens steep faces a little, like soft occlusion.
    glNormal3d(n[0], n[1], n[2]);
    float shade = .86 + .14 * n[1];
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
  } else if (b == BarbedWire) {
    // Coils of wire on crossed stakes: loops of thin dark strands, with
    // barbs catching the light.
    unsigned seed = unsigned(x) * 73856093u ^ unsigned(z) * 19349663u;
    double turn = seed % 2 ? 90 : 0; // along x or along z
    glRotated(turn, 0, 1, 0);
    for (double sx : {-.45, .45}) { // X-shaped stakes at each end
      glPushMatrix();
      glTranslated(sx, 0, 0);
      glRotated(28, 1, 0, 0);
      part(0, 0, 0, .05, .95, .05, 0x4a3a2a);
      glRotated(-56, 1, 0, 0);
      part(0, 0, 0, .05, .95, .05, 0x4a3a2a);
      glPopMatrix();
    }
    glBegin(GL_QUADS);
    for (int coil = 0; coil < 2; coil++) {
      double r = coil ? .3 : .38, cy = coil ? .42 : .4;
      for (int i = 0; i < 44; i++) {
        double a0 = i * .55, a1 = (i + 1) * .55;
        double x0 = -.5 + i / 44., x1 = -.5 + (i + 1) / 44.;
        double y0 = cy + r * sin(a0), z0 = r * cos(a0) + coil * .05,
               y1 = cy + r * sin(a1), z1 = r * cos(a1) + coil * .05;
        color(i % 2 ? 0x55575a : 0x6e7073);
        glVertex3d(x0, y0, z0);
        glVertex3d(x1, y1, z1);
        glVertex3d(x1, y1 + .02, z1);
        glVertex3d(x0, y0 + .02, z0);
        if (i % 3 == 0) { // a barb
          color(0x8a8c8e);
          glVertex3d(x0 - .03, y0 - .03, z0);
          glVertex3d(x0 + .03, y0 + .03, z0);
          glVertex3d(x0 + .03, y0 + .045, z0);
          glVertex3d(x0 - .03, y0 - .015, z0);
        }
      }
    }
    glEnd();
  } else if (b == TankTrap) {
    // A "hedgehog": three steel beams crossed at the middle, each leaning a
    // different way, rust-streaked where they meet.
    unsigned seed = unsigned(x) * 73856093u ^ unsigned(z) * 19349663u;
    glRotated(seed % 90, 0, 1, 0);
    glTranslated(0, .5, 0);
    const double lean[3][2] = {{55, 0}, {55, 120}, {55, 240}};
    for (auto &l : lean) {
      glPushMatrix();
      glRotated(l[1], 0, 1, 0);
      glRotated(l[0], 1, 0, 0);
      part(0, -.75, 0, .14, 1.5, .14, 0x4a4d50);
      part(0, -.75, 0, .04, 1.5, .2, 0x3c3f42); // the beam's web
      glPopMatrix();
    }
    part(0, -.12, 0, .3, .24, .3, 0x6b4a34); // rusty rivet plate
  } else if (b == Scrap) {
    glRotated(int(x * 39 + z * 73) % 180, 0, 1, 0);
    part(0, 0, 0, .62, .09, .4, 0x8c4932);
    glRotated(33, 0, 1, 0);
    part(.06, .09, 0, .2, .1, .67, 0x839596);
    part(.12, .17, 0, .045, .07, .66, 0xc5c1a5);
    part(-.16, .09, .08, .21, .17, .21, 0x4e565c);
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

// Vines grow from exposed faces of moss stone. They are part of the
// chunk mesh, so mining their anchor removes the whole hanging strand.
static void hangingVines(World &w, int x, int y, int z) {
  unsigned seed = positionHash(x, z, w.seed ^ (y * 439));
  for (int face = 0; face < 4; face++) {
    int dx = (face == 0) - (face == 1), dz = (face == 2) - (face == 3);
    if (w.get({x + dx, y, z + dz}))
      continue;
    unsigned h = positionHash(x + dx, z + dz, seed);
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    for (int strand = 0; strand < 2; strand++) {
      double a = (h % 137) * .07;
      int leaves = 5 + int(h % 16);
      h = h * 1664525u + 1013904223u;
      auto vertex = [&](double u, double v, double out) {
        glVertex3d(x + .5 + dx * (.52 + out) - dz * u, y + 1 - v,
                   z + .5 + dz * (.52 + out) + dx * u);
      };
      double last = strand * .46 - .23;
      for (int j = 0; j < leaves; j++) {
        double v = j * .155;
        if (j && w.get({x + dx, int(floor(y + .98 - v)), z + dz}))
          break;
        double next = strand * .46 - .23 + .08 * sin(a + j * .8);
        color(0x384822);
        vertex(last - .023, v, 0);
        vertex(last + .023, v, 0);
        vertex(next + .023, v + .16, 0);
        vertex(next - .023, v + .16, 0);
        double sign = (j % 2 ? 1 : -1), size = .13 + .055 * sin(a + j * 2);
        color((j + strand) % 3 ? 0x548438 : 0x86aa42);
        vertex(next, v + .02, .01);
        vertex(next + sign * size, v + .04, .06);
        vertex(next + sign * size * 1.25, v + .21, .09);
        vertex(next + sign * .03, v + .16, .055);
        last = next;
      }
    }
    glEnd();
    glEnable(GL_TEXTURE_2D);
  }
}

// Wildflowers form colour patches across the hills, with crossed petals
// visible from ground level and overhead. Called during the grass pass.
static void blossom(double x, double y, double z, int seed) {
  unsigned h = positionHash(floor(x / 5), floor(z / 5), seed);
  int colors[] = {0xc996ff, 0xffbb44, 0xff7891, 0xf7eed7, 0x9a9bff};
  double top = y + .38 + .1 * sin(x * 8 + z * 3);
  for (int k = 0; k < 5; k++) {
    double a = k * 1.256637, dx = cos(a), dz = sin(a);
    color(0x4c7636);
    glVertex3d(x - .022 * dz, y, z + .022 * dx);
    glVertex3d(x + .022 * dz, y, z - .022 * dx);
    glVertex3d(x, top, z);
    color(colors[h % 5]);
    glVertex3d(x, top - .04, z);
    glVertex3d(x + .14 * dx - .08 * dz, top + .06, z + .14 * dz + .08 * dx);
    glVertex3d(x + .14 * dx + .08 * dz, top + .06, z + .14 * dz - .08 * dx);
    color(0xffd049);
    glVertex3d(x, top + .065, z);
    glVertex3d(x + .06 * dx - .04 * dz, top, z + .06 * dz + .04 * dx);
    glVertex3d(x + .06 * dx + .04 * dz, top, z + .06 * dz - .04 * dx);
  }
}

// Tapered, uneven conifer boughs and bark, built from the saved tree cells.
static void vegetation(World &w, ChunkKey k) {
  for (int x = ChunkSize * k[0]; x < ChunkSize * (k[0] + 1); x++)
    for (int z = ChunkSize * k[1]; z < ChunkSize * (k[1] + 1); z++) {
      for (int y = 1; y < WorldHeight; y++) {
        int b = w.get({x, y, z});
        if (isProp(b)) {
          double floorY = y;
          for (int i = 0; i < 5; i++)
            floorY += clamp(density(w, {x + .5, floorY, z + .5}), -.25, .25);
          prop(x, floorY, z, b);
        }
        if (b == MossStone)
          hangingVines(w, x, y, z);
        if (b != Log && b != CharredLog && b != PineLeaves)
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
  map<pair<int, int>, bool> charcoal; // charred() answers, per column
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
    auto biome = w.biome(floor(x), floor(z));
    if (biome == Biome::Wildflowers && i % 3 &&
        sin(x * .49) + cos(z * .37) > -.68)
      blossom(x, y, z, w.seed);
    bool ferns = biome == Biome::Sequoia;
    // Savanna grass grows tall and golden; marsh reeds taller still, some
    // with brown cattail heads.
    bool dry = biome == Biome::Savanna, reeds = biome == Biome::Marsh;
    // Burnt forest: most stubble burnt away, the rest black and grey.
    bool burnt =
        biome == Biome::Burnt && charred(w, floor(x), floor(z), charcoal);
    if (burnt && i % 3)
      continue;
    double tall = reeds ? .55 : dry ? .3 : .08;
    int tip = burnt   ? (i % 2 ? 0x2b2725 : 0x5d5850)
              : ferns ? 0x59914b
              : dry   ? (i % 3 ? 0xc9a85a : 0xa88f4c)
              : reeds ? (i % 3 ? 0x6d7d45 : 0x8a8a52)
              : i % 4 ? 0xa3a55a
                      : 0xc5ac60;
    for (int j = 0; j < 6; j++) {
      double a = j * 2.4, dx = cos(a), dz = sin(a), r = (rng() % 100) * .0014;
      double top = y + tall + (rng() % 100) * .002 * (1 + 3 * (dry || reeds));
      color(0x474926);
      glVertex3d(x + dx * r - .03 * dz, y - .05, z + dz * r + .03 * dx);
      glVertex3d(x + dx * r + .03 * dz, y - .05, z + dz * r - .03 * dx);
      color(tip);
      glVertex3d(x + dx * (r + .08), top, z + dz * (r + .08));
      if (reeds && j < 2 && i % 4 == 0) { // a cattail: a small brown spike
        double cx = x + dx * (r + .08), cz = z + dz * (r + .08);
        color(0x5a3b22);
        glVertex3d(cx - .03, top - .2, cz);
        glVertex3d(cx + .03, top - .2, cz);
        glVertex3d(cx, top + .02, cz);
      }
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
    int texture = q.block == Redwood && q.side / 2 == 1 ? redwoodEnd : q.block;
    if (texture != prev) {
      if (prev)
        glEnd();
      prev = texture;
      glBindTexture(GL_TEXTURE_2D, tex[prev]);
      glBegin(GL_QUADS);
    }
    // Normal from the side: axis * 2 + (1 if facing the positive way).
    float normal[3] = {0, 0, 0};
    normal[q.side / 2] = q.side % 2 ? 1 : -1;
    glNormal3fv(normal);
    float shade[] = {.92, .95, .8, 1, .9, .93}; // a touch of occlusion
    color(0xffffff, shade[q.side]);
    for (int i = 0; i < 4; i++) {
      int a = i == 1 || i == 2, b = i >= 2;
      Cell p = q.origin;
      for (int j = 0; j < 3; j++)
        p[j] += a * q.u[j] + b * q.v[j];
      double u = p[q.side / 2 == 0 ? 2 : 0], v = p[q.side / 2 == 1 ? 2 : 1];
      if (texture == Redwood)
        glTexCoord2d(u * .8, v * .23);
      else
        glTexCoord2d(u, v);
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
    glNormal3f(0, 1, 0); // plants have no normals of their own: face up
    vegetation(w, k);
  }
  glEndList();
  return id;
}

// --- Water blocks ------------------------------------------------------------
// Water is see-through, so it has a display list of its own per chunk,
// drawn after everything solid (drawWater). Its surface is a sheet whose
// corners are each shared by four cells, at the average height of the
// water in them, so a current slopes smoothly down from its source.

// How high the water in cell (x, y, z) stands: -1 if it holds none, 1 if
// it is full (falling, or with more water on top), otherwise its level.
static double waterHeight(World &w, int x, int y, int z) {
  int b = w.get({x, y, z});
  if (!isFluid(b))
    return -1;
  if (b == Falling || isFluid(w.get({x, y + 1, z})))
    return 1;
  return fluidLevel(b) / 9.;
}
// The height of the surface at grid corner (x, z) of layer y: the corner
// shared by cells x - 1..x and z - 1..z.
static double cornerHeight(World &w, int x, int y, int z) {
  double total = 0;
  int n = 0;
  for (int i : {x - 1, x})
    for (int k : {z - 1, z}) {
      double h = waterHeight(w, i, y, k);
      if (h >= 1)
        return 1; // meets a full cell: no gap under its top
      if (h >= 0)
        total += h, n++;
    }
  return n ? total / n : 0;
}

static GLuint compileWater(World &w, ChunkKey k) {
  PROFILE("chunk compile (water)");
  if (!w.chunkEdited(k))
    return 0; // water is never generated, only poured: none here
  int X = k[0] * ChunkSize, Z = k[1] * ChunkSize;
  GLuint id = 0;
  for (int y = 1; y < WorldHeight; y++)
    for (int z = Z; z < Z + ChunkSize; z++)
      for (int x = X; x < X + ChunkSize; x++) {
        int b = w.get({x, y, z});
        if (!isFluid(b))
          continue;
        if (!id) { // the chunk's first water: start its list
          id = glGenLists(1);
          glNewList(id, GL_COMPILE);
          glBegin(GL_QUADS);
        }
        // Still water is deep green-blue; currents are paler and foamier.
        int tint = b == Water ? 0x3a7a80 : b == Falling ? 0x8fbfc0 : 0x5f9a98;
        double shimmer = .93 + .07 * sin(x * 1.7 + z * 2.3 + y);
        // Corner heights, going round: (x, z), (x+1, z), (x+1, z+1), (x, z+1).
        double h[4] = {cornerHeight(w, x, y, z), cornerHeight(w, x + 1, y, z),
                       cornerHeight(w, x + 1, y, z + 1),
                       cornerHeight(w, x, y, z + 1)};
        int cx[4] = {x, x + 1, x + 1, x}, cz[4] = {z, z, z + 1, z + 1};
        // Every face is lit as if it faced the sky: water glows evenly
        // rather than going dark on its sides.
        glNormal3f(0, 1, 0);
        if (!isFluid(w.get({x, y + 1, z}))) { // the surface
          color(tint, shimmer, .74);
          for (int i : {0, 3, 2, 1})
            glVertex3d(cx[i], y + h[i], cz[i]);
        }
        // Sides, where the water meets air (not solid cubes, more water or
        // the sea).
        // side s runs from corner s to corner (s + 1) % 4 of the ring above:
        // 0: z edge (north), 1: x+1 edge (east), 2: z+1 edge, 3: x edge.
        for (int s = 0; s < 4; s++) {
          int nx = s == 1   ? x + 1
                   : s == 3 ? x - 1
                            : x,
              nz = s == 0   ? z - 1
                   : s == 2 ? z + 1
                            : z;
          int nb = w.get({nx, y, nz});
          if (isFluid(nb) || isCube(nb) || w.seaAt({nx, y, nz}))
            continue;
          int a = s, e = (s + 1) % 4;
          color(tint, shimmer * .9, .7);
          glVertex3d(cx[a], y, cz[a]);
          glVertex3d(cx[e], y, cz[e]);
          glVertex3d(cx[e], y + h[e], cz[e]);
          glVertex3d(cx[a], y + h[a], cz[a]);
        }
        // The underside, over open air.
        if (Cell under{x, y - 1, z}; !w.get(under) && !w.seaAt(under)) {
          color(tint, shimmer * .8, .7);
          for (int i = 0; i < 4; i++)
            glVertex3d(cx[i], y, cz[i]);
        }
      }
  if (id) {
    glEnd();
    glEndList();
  }
  return id;
}

// --- The chunk cache ---------------------------------------------------------

static map<ChunkKey, GLuint> lists;      // compiled display list per chunk
static map<ChunkKey, GLuint> waterLists; // ...and of its water, if any
static void rebuildWater(World &w, ChunkKey k) {
  if (auto it = waterLists.find(k); it != waterLists.end()) {
    glDeleteLists(it->second, 1);
    waterLists.erase(it);
  }
  if (GLuint id = compileWater(w, k))
    waterLists[k] = id;
}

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
    for (auto &[key, list] : waterLists)
      glDeleteLists(list, 1);
    waterLists.clear();
  }
  auto inView = [&](ChunkKey k) {
    return abs(k[0] - center[0]) <= ViewChunks &&
           abs(k[1] - center[1]) <= ViewChunks;
  };
  // Forget chunks that are now out of range.
  for (auto *cache : {&lists, &waterLists})
    erase_if(*cache, [&](auto &e) {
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
  // Moving water only needs its own mesh rebuilt.
  for (ChunkKey k : w.staleWater)
    if (lists.contains(k))
      rebuildWater(w, k);
  w.staleWater.clear();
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
        rebuildWater(w, k);
        builtOne = true;
      }
}

void drawChunks() {
  for (auto &[k, list] : lists)
    glCallList(list);
}

void drawWater() {
  if (waterLists.empty())
    return;
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE); // water behind water still shows through
  for (auto &[k, list] : waterLists)
    glCallList(list);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}
