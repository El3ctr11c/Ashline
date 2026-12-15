#include "flight.hpp"
#include "game.hpp"
#include "menu.hpp"
#include "sky.hpp"
#include "terrain.hpp"
#include <SDL3/SDL_opengl.h>
#include <random>
using namespace std;
static int palette[] = {0,        0x956846, 0x92918a, 0x71432f, 0xd79d5f,
                        0xad5540, 0xdc8952, 0x898b51, 0x315840, 0xc3ac79,
                        0xe2f0fa, 0x97b96b, 0xbdd4de};
// Additional texture slots are surface finishes, never saved block IDs.
constexpr int frost = Sand + 1, pasture = Sand + 2, winterPine = Sand + 3;
static void color(int c, float f = 1, float alpha = 1) {
  glColor4f((c >> 16) * f / 255, ((c >> 8) & 255) * f / 255,
            (c & 255) * f / 255, alpha);
}
static GLuint tex[Count];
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
    glBindTexture(GL_TEXTURE_2D, tex[b]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 16, 16, 0, GL_RGB, GL_UNSIGNED_BYTE,
                 pix);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
}
static void landscape(World &w, ChunkKey k) {
  auto faces = surface(w, k);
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
        if (isCrop(b) || b == Pump) {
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
  auto quads = mesh(w, k);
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
  landscape(w, k);
  vegetation(w, k);
  glEndList();
  return id;
}
void rect(float x, float y, float w, float h, int c, float alpha = 1) {
  color(c, 1, alpha);
  glBegin(GL_QUADS);
  glVertex2f(x, y);
  glVertex2f(x + w, y);
  glVertex2f(x + w, y + h);
  glVertex2f(x, y + h);
  glEnd();
}
void label(int x, int y, string word, int c, int s = 2) {
  static const string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+./";
  static const unsigned char font[][5] = {
      {126, 9, 9, 9, 126},   {127, 73, 73, 73, 54},  {62, 65, 65, 65, 34},
      {127, 65, 65, 34, 28}, {127, 73, 73, 73, 65},  {127, 9, 9, 9, 1},
      {62, 65, 73, 73, 122}, {127, 8, 8, 8, 127},    {65, 65, 127, 65, 65},
      {32, 64, 65, 63, 1},   {127, 8, 20, 34, 65},   {127, 64, 64, 64, 64},
      {127, 2, 12, 2, 127},  {127, 4, 8, 16, 127},   {62, 65, 65, 65, 62},
      {127, 9, 9, 9, 6},     {62, 65, 81, 33, 94},   {127, 9, 25, 41, 70},
      {38, 73, 73, 73, 50},  {1, 1, 127, 1, 1},      {63, 64, 64, 64, 63},
      {31, 32, 64, 32, 31},  {127, 32, 24, 32, 127}, {99, 20, 8, 20, 99},
      {3, 4, 120, 4, 3},     {97, 81, 73, 69, 67},   {62, 81, 73, 69, 62},
      {0, 66, 127, 64, 0},   {66, 97, 81, 73, 70},   {34, 65, 73, 73, 54},
      {24, 20, 18, 127, 16}, {39, 69, 69, 69, 57},   {62, 73, 73, 73, 50},
      {1, 113, 9, 5, 3},     {54, 73, 73, 73, 54},   {38, 73, 73, 73, 62},
      {8, 8, 8, 8, 8},       {8, 8, 62, 8, 8},       {0, 96, 96, 0, 0},
      {32, 16, 8, 4, 2}};
  for (char ch : word) {
    auto n = chars.find(ch);
    if (n != string::npos)
      for (int i = 0; i < 5; i++)
        for (int j = 0; j < 7; j++)
          if (font[n][i] & (1 << j))
            rect(x + i * s, y + j * s, s, s, c);
    x += 6 * s;
  }
}
static void box(double x, double y, double z, double r, double h, int c) {
  glPushMatrix();
  glTranslated(x, y, z);
  glScaled(r, h, r);
  color(c);
  for (int i = 0; i < 3; i++)
    for (int t : {0, 1}) {
      glBegin(GL_QUADS);
      for (int j = 0; j < 4; j++) {
        int a[3];
        a[i] = t;
        a[(i + 1) % 3] = j == 1 || j == 2;
        a[(i + 2) % 3] = j >= 2;
        glVertex3iv(a);
      }
      glEnd();
    }
  glPopMatrix();
}
static int finishes[] = {0xdb8e37, 0xf4aa3d, 0x419287, 0xd8802e, 0xb64c34,
                         0x527582, 0x447779, 0x9b6842, 0,        0,
                         0x5786bd, 0xd9dfcf, 0xb97529, 0x5c878b, 0x626cb1,
                         0x49c4da, 0x2582ab, 0xb68152, 0x9c7353, 0xeac054,
                         0x8e5943, 0x80c2cc, 0xb98d55};
static void part(double x, double y, double z, double w, double h, double depth,
                 int c) {
  glPushMatrix();
  glTranslated(x - w / 2, y, z - depth / 2);
  glScaled(w, h, depth);
  for (int d = 0; d < 3; d++)
    for (int side = 0; side < 2; side++) {
      color(c, d == 1 ? 1 : d == 2 ? .83 : .62);
      glBegin(GL_QUADS);
      for (int i = 0; i < 4; i++) {
        int v[3];
        v[d] = side;
        v[(d + 1) % 3] = i == 1 || i == 2;
        v[(d + 2) % 3] = i >= 2;
        glVertex3iv(v);
      }
      glEnd();
    }
  glPopMatrix();
}
void wildlife(World &, Player &, int);
// Original riveted airship silhouettes. The server supplies hull position and
// heading.
static void dirigible(double x, double y, double z, double heading, int tick) {
  glPushMatrix();
  glTranslated(x, y, z);
  glRotated(90 - heading * 57.29578, 0, 1, 0);
  glBegin(GL_QUADS);
  for (int i = 0; i < 44; i++)
    for (int j = 0; j < 24; j++) {
      double shade = .78 + .25 * sin((j + .5) * .261799) + .06 * (j % 2);
      int tint = i == 6 || i == 7 || i == 35 ? 0x9b482e
                 : i % 6 == 0                ? 0x817b65
                                             : 0xc1b08b;
      color(tint, shade);
      for (int k = 0; k < 4; k++) {
        double f = (i + (k > 1)) / 44.,
               a = (j + (k == 1 || k == 2)) * .26179939;
        double radius =
            3.6 * pow(max(0., sin(f * 3.14159265)), .49) * (.72 + .48 * f);
        glVertex3d((f - .5) * 31, radius * sin(a), radius * cos(a));
      }
    }
  glEnd();
  for (int i = 0; i < 4; i++) {
    glPushMatrix();
    glRotated(i * 90., 1, 0, 0);
    color(0x594f40);
    glBegin(GL_QUADS);
    glVertex3d(-15, 0, 0);
    glVertex3d(-15.6, 4.8, 0);
    glVertex3d(-13.4, 4.5, 0);
    glVertex3d(-9, 1.3, 0);
    glEnd();
    glPopMatrix();
  }
  color(0x473c32);
  glBegin(GL_LINES);
  for (double side : {-1., 1.})
    for (double pos : {-5., -2., 1., 4., 7.}) {
      glVertex3d(pos, -2, side * 1.5);
      glVertex3d(pos * .79, -4.45, side * .64);
    }
  glEnd();
  for (double side : {-1., 1.}) {
    part(5, -5.22, side * 1.13, 1.5, .68, .63, 0x293139);
    for (int j = 0; j < 3; ++j)
      part(5 + j * .42, -5.22, side * 1.13, .14, .74, .71, 0x65efe0);
  }
  part(1, -5.1, 0, 11, .96, 1.6, 0x473d34);
  part(3, -5.5, 0, 5, .45, 1.5, 0x262d2e);
  for (double side : {-1., 1.}) {
    for (int i = 0; i < 9; i++)
      part(-3 + i, -4.91, side * .81, .55, .37, .05, 0xffc670);
    glPushMatrix();
    glTranslated(-5, -3.74, side * 1.85);
    part(0, -.29, 0, 2, .62, .68, 0x554e40);
    glRotated(tick * 15., 1, 0, 0);
    part(-1.1, -1.06, 0, .12, 2.12, .17, 0x2d2b25);
    glPopMatrix();
  }
  glPopMatrix();
}
static void skyTraffic(Game &g, Player &p, int tick) {
  auto &w = g.w;
  glFogf(GL_FOG_START, 26);
  glFogf(GL_FOG_END, 91);
  for (int i = 0; i < int(w.ships.size()); ++i) {
    if (i == p.helm && !w.chase)
      continue;
    auto &s = w.ships[i];
    bool active = any_of(g.people.begin(), g.people.end(),
                         [&](auto &kv) { return kv.second.helm == i; });
    dirigible(s.x, s.y, s.z, s.yaw, active ? tick : 0);
  }
  for (auto &shot : w.flights) {
    int elapsed = age(tick, shot.birth);
    if (shot.kind == Projectile::SupplyDrop) {
      double f = elapsed / 165.;
      double h = lerp(shot.start[1], shot.end[1] + .5, f * f);
      part(shot.start[0], h, shot.start[2], .56, .95, .56, 0x292f33);
      part(shot.start[0], h + .54, shot.start[2], .6, .24, .60, 0xf38d36);
      continue;
    }
    if (elapsed >= 36)
      continue;
    for (int j = 0; j <= 7; j++) {
      double t = max(0., (elapsed - j) / 36.);
      double r =
          (shot.kind == Projectile::FluxCannon ? 2.5 : 1) * (.13 - .011 * j);
      double x = lerp(shot.start[0], shot.end[0] + .5, t),
             y = lerp(shot.start[1], shot.end[1] + .5, t),
             z = lerp(shot.start[2], shot.end[2] + .5, t);
      part(x, y, z, 2 * r, 2 * r, 2 * r,
           j == 0                                 ? 0xffedc4
           : shot.kind == Projectile::FluxCannon  ? 0x44ffcf
           : shot.kind == Projectile::CometRocket ? 0x81ede7
                                                  : 0xff6927);
    }
  }
  for (auto &b : w.bursts) {
    double t = age(tick, b.start) / 60.;
    for (int i = 0; i < 65; i++) {
      double a = i * 2.4, r = 5 * t * (.51 + .49 * cos(i * 71.)),
             s = .33 * (1 - t);
      part(b.center[0] + r * cos(a), b.center[1] + r * (1.5 + sin(i * 4.)) + 1,
           b.center[2] + r * sin(a), s, s, s,
           t > .48 ? 0x68655f
           : i % 2 ? 0xff9532
                   : 0xffeb98);
    }
  }
}

static void riverSurface(const World &w, const Player &p, int clock) {
  double t = clock / 60.;
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glBegin(GL_QUADS);
  for (int z = int(p.z) - 62; z < int(p.z) + 62; z++) {
    int channel = round((p.x - w.channel(z)) / 144.);
    double a = w.channel(z) + channel * 144.,
           b = w.channel(z + 1) + channel * 144.;
    if (abs(p.x - a) > 76)
      continue;
    double u = riverWidth(z) + 1.7, v = riverWidth(z + 1) + 1.7;
    for (int n = -12; n < 12; n++) {
      double shimmer = .87 + .055 * cos(z * 3.2 + n * .61 + t * 2) +
                       .065 * sin(t * 2.4 + n + z * .9);
      color(abs(n) > 9 ? 0x689789 : 0x416f74, shimmer, .89);
      glVertex3d(a + u * n / 12, 17, z);
      glVertex3d(a + u * (n + 1) / 12, 17, z);
      glVertex3d(b + v * (n + 1) / 12, 17, z + 1);
      glVertex3d(b + v * n / 12, 17, z + 1);
      if (sin(z * 21.7 + n * 58.41 + t * .2) > .93) {
        double x = a + n * u / 12., y = z + .5 + .2 * sin(t + z);
        color(0xb6d7c9, 1, .5);
        glVertex3d(x, 17.012, y);
        glVertex3d(x + .54, 17.012, y);
        glVertex3d(x + .52, 17.012, y + .045);
        glVertex3d(x, 17.012, y + .045);
      }
    }
  }
  glEnd();
  glDisable(GL_BLEND);
}
static void rainLines(const Player &p, int clock, double rain, bool snow) {
  if (rain <= 0)
    return;
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glPointSize(3);
  glBegin(snow ? GL_POINTS : GL_LINES);
  color(snow ? 0xffffff : 0xc2dae1, 1, (snow ? .88 : .44) * rain);
  for (int i = 0; i < 1450; i++) {
    auto wrap = [](double v) { return v - 24 * floor(v / 24) - 12; };
    double x = p.x + wrap(i * .81719 + clock * (snow ? .005 : .041) - p.x);
    double y = p.y + wrap(i * 3.121 - clock * (snow ? .026 : .31) - p.y);
    double z = p.z + wrap(i * 5.3719 - p.z);
    glVertex3d(x, y, z);
    if (!snow)
      glVertex3d(x + .057, y - .46, z);
  }
  glEnd();
  glPointSize(1);
  glDisable(GL_BLEND);
}

static void machinery(World &w, Player &p, int clock) {
  constexpr int black = 0x202a2c, steel = 0x7e8984, yellow = 0xffb641;
  for (auto &[pos, m] : w.machines) {
    auto [x, y, z] = pos;
    if (abs(p.x - x) > 62 || abs(p.z - z) > 62)
      continue;
    glPushMatrix();
    glTranslated(x + .5, y, z + .5);
    int b = m.type, c = finishes[b - Generator],
        led = m.active ? 0x78ffbc : 0xef5b39;
    double t = clock % 60 / 60.;
    if (b >= Solar) {
      if (b == Door || b == Window || b == Bench) {
        glRotated(90 * m.dir, 0, 1, 0);
        if (b == Bench) {
          part(0, .42, 0, 1, .1, .72, 0xb98d55);
          part(0, .62, -.32, 1, .23, .09, 0x95673c);
          for (int s : {-1, 1})
            part(s * .4, 0, 0, .09, .43, .65, black);
        } else {
          for (int s : {-1, 1})
            part(s * .47, 0, 0, .06, 1, .15, steel);
          if (b == Window) {
            for (double h : {0., .46, .92})
              part(0, h, 0, .99, .08, .12, black);
            part(0, 0, 0, .055, 1, .13, black);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            color(0x8cdacc, 1, .24);
            glBegin(GL_QUADS);
            glVertex3d(-.48, 0, 0);
            glVertex3d(.48, 0, 0);
            glVertex3d(.48, 1, 0);
            glVertex3d(-.48, 1, 0);
            glEnd();
            glDisable(GL_BLEND);
          } else if (!m.charge) {
            for (int i = 0; i < 5; i++)
              part(0, i * .2, 0, .9, .185, .13, c);
            part(.32, .42, 0, .08, .22, .22, yellow);
          }
        }
        glPopMatrix();
        continue;
      }
      if (b == Lamp) {
        part(0, 0, 0, .94, .22, .94, black);
        part(0, .22, 0, .72, .66, .72, m.active ? 0xffed88 : 0x4b5252);
        part(0, .88, 0, .88, .10, .88, black);
        for (int i = 0; i < 4; i++) {
          glRotated(90, 0, 1, 0);
          part(.36, .2, .36, .08, .72, .08, steel);
        }
      } else if (b == Wind) {
        part(0, 0, 0, .28, 3.1, .28, steel);
        part(0, 2.92, 0, .58, .46, .8, black);
        glTranslated(0, 3.15, .45);
        glRotated(clock * 2., 0, 0, 1);
        for (int i = 0; i < 3; i++) {
          glRotated(120, 0, 0, 1);
          part(0, .05, 0, .18, 1.55, .12, 0xe6dfb9);
          part(0, 1.38, 0, .18, .23, .135, 0xe46735);
        }
        part(0, -.18, .08, .36, .36, .26, yellow);
      } else if (b == Solar) {
        part(0, 0, 0, .3, .53, .3, steel);
        glTranslated(0, .55, 0);
        glRotated(24, 1, 0, 0);
        part(0, 0, 0, 1, .08, 1, 0xb1c4bb);
        for (int i = -1; i <= 1; i++)
          for (int j = -1; j <= 1; j++)
            part(.322 * i, .08, .322 * j, .297, .03, .297, 0x284d80);
      } else if (b == Pipe) {
        part(0, .29, 0, .42, .42, .42, steel);
        for (int i = 0; i < 3; i++)
          for (int s : {-1, 1}) {
            Cell q = pos;
            q[i] += s;
            int adj = w.get(q);
            if (adj != Pump && adj != Tank && adj != Pipe)
              continue;
            part(i == 0 ? s * .29 : 0, i == 1 ? (s < 0 ? 0 : .48) : .35,
                 i == 2 ? s * .29 : 0, i == 0 ? .6 : .3, i == 1 ? .55 : .3,
                 i == 2 ? .6 : .3, m.active ? 0x43b2ce : 0x61696d);
          }
      } else if (b == Tank) {
        part(0, 0, 0, .91, .97, .91, black);
        part(0, .08, 0, .94, .83 * m.charge / 24., .94, 0x449bb4);
        for (int i = 0; i < 4; i++) {
          glRotated(90, 0, 1, 0);
          part(.42, 0, .42, .14, 1, .14, steel);
        }
        part(0, .92, 0, 1, .08, 1, 0xdec891);
      } else if (b == Ramp || b == Slab) {
        glRotated(-90 * m.dir, 0, 1, 0);
        if (b == Slab)
          part(0, 0, 0, 1, .5, 1, c);
        else {
          for (int i = 0; i < 16; i++)
            part(0, 0, (i + .5) / 16. - .5, 1, 1 - i / 16., 1. / 16,
                 i % 4 ? c : 0x936043);
        }
      } else {
        part(0, 0, 0, .94, .8, .94, c);
        part(0, .8, 0, 1, .14, 1, black);
        part(0, .34, .48, .74, .2, .05, led);
        if (b == Sequencer)
          for (int i = 0; i < 4; i++) {
            part((i - 1.5) * .205, .95, 0, .16, .06, .32,
                 m.charge & (1 << i) ? 0x60ebbb : 0x495252);
            if (i == m.dir)
              part((i - 1.5) * .205, .95, .29, .16, .05, .1, yellow);
          }
        else if (b == Switch) {
          glRotated(m.charge ? 20 : -20, 0, 0, 1);
          part(0, .8, 0, .17, .5, .17, yellow);
        } else
          for (int i = 0; i <= m.dir; i++)
            part(-.24 + .24 * i, .95, 0, .14, .06, .28, yellow);
      }
      glPopMatrix();
      continue;
    }
    if (b == Belt) {
      glRotated(-90 * m.dir, 0, 1, 0);
      part(0, .05, 0, .86, .35, 1, black);
      for (double side : {-.42, .42})
        part(side, .38, 0, .09, .15, 1, yellow);
      for (int i = 0; i < 7; i++)
        part(0, .4, .43 - (i + (m.active ? t : 0)) * .14, .73, .06, .092,
             steel);
      for (int i = 0; i < 4; i++)
        for (int s : {-1, 1})
          part(s * i * .055, .462, i * .065 - .12, .09, .015, .092, yellow);
      if (m.stock)
        part(0, .49, .28 - t * .56, .34, .25, .35,
             m.item == IronOre ? 0xe39865 : 0xc4c8c9);
    } else if (b == Cable) {
      part(0, .26, 0, .4, .4, .4, black);
      for (int i = 0; i < 3; i++)
        for (int s : {-1, 1}) {
          Cell q = pos;
          q[i] += s;
          if (!w.machines.contains(q))
            continue;
          part(i == 0 ? s * .26 : 0, i == 1 ? (s < 0 ? 0 : .45) : .37,
               i == 2 ? s * .26 : 0, i == 0 ? .56 : .18, i == 1 ? .55 : .18,
               i == 2 ? .56 : .18, yellow);
        }
    } else {
      part(0, -.09, 0, .97, .21, .97, black);
      if (b == Drill || b == Press) {
        for (double a : {-.36, .36})
          for (double d : {-.36, .36})
            part(a, .12, d, .105, .79, .105, steel);
        part(0, .79, 0, .96, .21, .96, c);
        if (b == Drill) {
          glPushMatrix();
          if (m.active)
            glRotated(t * 360, 0, 1, 0);
          for (int i = 0; i < 7; i++) {
            glRotated(27, 0, 1, 0);
            part(0, .11 + i * .1, 0, .19 + .048 * i, .105, .24,
                 i % 2 ? yellow : 0x914422);
          }
          glPopMatrix();
        } else {
          double lift = m.active ? .12 * (1 + cos(t * 6.283)) : 0;
          part(0, .4, 0, .28, .4, .28, steel);
          part(0, .25 + lift, 0, .72, .16, .7, c);
          part(0, .12, 0, .68, .12, .66, steel);
        }
      } else {
        part(0, .12, 0, .92, .77, .92, c);
        part(0, .89, 0, .98, .09, .98, black);
        if (b == Furnace) {
          part(0, .91, -.23, .29, .35, .29, black);
          part(0, 1.21, -.23, .36, .06, .36, steel);
          for (int i = 0; i < 4; i++) {
            glRotated(90, 0, 1, 0);
            part(0, .23, .46, .72, .48, .045, black);
            for (int j = 0; j < 3; j++)
              part(0, .31 + j * .12, .49, .52, .07, .04,
                   m.active ? 0xff8b2e : 0x50382c);
          }
        } else if (b == Crate) {
          for (double s : {-.31, .31}) {
            part(s, .1, 0, .085, .91, .99, steel);
            part(0, .1, s, .99, .87, .085, steel);
          }
          part(0, .53, .47, .19, .21, .07, yellow);
        } else {
          for (int i = 0; i < 4; i++) {
            glRotated(90, 0, 1, 0);
            for (int j = 0; j < 5; j++)
              part(0, .24 + j * .105, .466, .6, .064, .03,
                   b == Battery && m.charge > j * 24 ? 0x56eacc : black);
          }
          if (b == Generator)
            for (int i = -1; i <= 1; i++)
              part(i * .27, .96, 0, .16, .14, .6, steel);
        }
      }
    }
    part(0,
         b == Belt    ? .21
         : b == Cable ? .4
                      : .82,
         b == Cable ? .21 : .506, .2, .09, .032, led);
    glPopMatrix();
  }
}
static string machineInfo(const Machine &m) {
  string s = blockNames[m.type];
  s += m.active == 0 ? " / OFF" : m.active == 1 ? " / RUN" : " / GRID";
  if (m.type >= Door)
    return blockNames[m.type];
  if (!m.sources.empty() && !m.enabled && m.type != Lamp && m.type != Logic)
    return string(blockNames[m.type]) + " / PAUSED BY WIRE";
  if (m.type == Lamp)
    return m.active ? "LAMP ON" : "LAMP OFF";
  if (m.type == Slab || m.type == Ramp)
    return blockNames[m.type];
  if (m.type == Wind || m.type == Solar)
    s += " / " + to_string(m.charge) + " POWER";
  if (m.type == Tank)
    s += " / " + to_string(m.charge) + " WATER";
  if (m.type == Logic)
    s += " / " + string(array{"AND", "OR", "NOT"}[m.dir % 3]);
  if (m.type == Sequencer) {
    s += " / ";
    for (int i = 0; i < 4; i++)
      s += m.charge & (1 << i) ? "1" : "0";
    s += " / STEP " + to_string(m.dir + 1);
  }
  if (m.type == Generator)
    s += " / LOG " + to_string(m.input);
  if (m.type == Battery || m.type == Generator)
    s += " / " + to_string(m.charge) + " POWER";
  if (m.type == Belt)
    s += " / " + string(array{"NORTH", "EAST", "SOUTH", "WEST"}[m.dir]);
  if (m.type == Furnace || m.type == Press)
    s += " / IN " + to_string(m.input);
  if (m.stock)
    s += " / " + to_string(m.stock) + " " + blockNames[m.item];
  return s;
}
static Point socketPoint(Cell p, bool output, int pin = -1) {
  if (pin >= 0)
    return {p[0] + .14, p[1] + 1.045, p[2] + (pin ? .82 : .18)};
  return {p[0] + (output ? .81 : .19), p[1] + 1.045, p[2] + .84};
}
static void wires(World &w, const Player &p, int clock, bool editing) {
  for (auto &[at, m] : w.machines) {
    if (abs(p.x - at[0]) > 40 || abs(p.z - at[2]) > 40)
      continue;
    for (bool out : {false, true}) {
      if (!(out ? hasOutputPin(m.type) : hasInputPin(m.type)))
        continue;
      bool dual = !out && m.type == Logic;
      for (int idx = 0; idx < (dual ? 2 : 1); idx++) {
        auto [x, y, z] = socketPoint(at, out, dual ? idx : -1);
        part(x, y - .14, z, .205, .13, .205, 0x14242b);
        part(x, y - .02, z, .16, .095, .16,
             out   ? 0x43eaff
             : idx ? 0xff8253
                   : 0xffca4c);
      }
    }
    for (int idx = 0; idx < int(m.sources.size()); idx++) {
      Cell src = m.sources[idx];
      if (!w.machines.contains(src))
        continue;
      auto a = socketPoint(src, true),
           b = socketPoint(at, false, m.type == Logic ? m.pin(idx) : -1);
      bool on = w.machines.at(src).active;
      auto point = [&](double t) {
        return Point{lerp(a[0], b[0], t),
                     lerp(a[1], b[1], t) + .19 - .63 * 4 * t * (1 - t),
                     lerp(a[2], b[2], t) + .17 * sin(t * 3.14159)};
      };
      for (int pass = 0; pass < 2; pass++) {
        glDepthFunc(GL_LEQUAL);
        glLineWidth(pass ? 3 : 6);
        color(pass ? (on ? 0x4bf4c4 : 0xb06a3e) : 0x18212a);
        glBegin(GL_LINE_STRIP);
        glVertex3dv(a.data());
        for (int j = 0; j <= 32; j++)
          glVertex3dv(point(j / 32.).data());
        glVertex3dv(b.data());
        glEnd();
      }
      glLineWidth(1);
      if (on) {
        auto [x, y, z] = point(clock % 72 / 72.);
        part(x, y - .04, z, .085, .085, .085, 0xfffacf);
      }
    }
  }
  glDepthFunc(GL_LESS);
  if (editing && p.lead[1] >= 0) {
    auto start = socketPoint(p.lead, true);
    color(0x57ffff);
    glBegin(GL_LINES);
    glVertex3dv(start.data());
    glVertex3d(p.x + .18 * sin(p.in.yaw) * cos(p.in.pitch),
               p.y + 1.6 + .18 * sin(p.in.pitch),
               p.z - .18 * cos(p.in.yaw) * cos(p.in.pitch));
    glEnd();
  }
}
static void deviceTags(World &w, const Player &p, int cx, int cy) {
  if (cx < 440 || cy < 265)
    return;
  const double cs = cos(p.in.yaw), sn = sin(p.in.yaw), cp = cos(p.in.pitch),
               sp = sin(p.in.pitch);
  for (const auto &[loc, m] : w.machines) {
    if (!hasOutputPin(m.type) && !hasInputPin(m.type))
      continue;
    double x = loc[0] + .5 - p.x, y = loc[1] + 1.36 - p.y - 1.6,
           z = loc[2] + .5 - p.z;
    double flat = x * sn - z * cs, depth = flat * cp + y * sp;
    if (depth < 1 || hypot(hypot(x, z), y) > 9.2)
      continue;
    double scale = cy * .09 / (.065 * depth);
    int u = cx + scale * (x * cs + z * sn),
        v = cy - scale * (y * cp - flat * sp);
    if (u < 75 || u > 2 * cx - 75 || v < 34 || v > 2 * cy - 165 ||
        (u < 330 && v < 205))
      continue;
    string text = blockNames[m.type];
    if (m.type == Logic)
      text = array{"AND", "OR", "NOT"}[m.dir % 3];
    if (m.type == Switch || m.type == Lamp)
      text += m.active ? " ON" : " OFF";
    int left = u - int(text.size()) * 6;
    rect(left - 7, v - 23, 14 + text.size() * 12, 23, 0x0b171a, .92);
    label(left, v - 18, text, m.active ? 0x85f3c7 : 0xffdfa2);
    if (m.type == Logic) {
      for (int idx : {0, 1}) {
        auto pin = socketPoint(loc, false, idx);
        double a = pin[0] - p.x, b = pin[1] - p.y - 1.6, c = pin[2] - p.z;
        double f = a * sn - c * cs, D = f * cp + b * sp;
        if (D < .3)
          continue;
        int sx = cx + cy * .09 / .065 * (a * cs + c * sn) / D,
            sy = cy - cy * .09 / .065 * (b * cp - f * sp) / D;
        rect(sx - 27, sy - 10, 18, 19, 0x112127);
        label(sx - 23, sy - 8, idx ? "B" : "A", idx ? 0xff9966 : 0xffca4c);
      }
    } else if (hasInputPin(m.type)) {
      rect(u - 34, v, 34, 14, 0x183135, .96);
      label(u - 23, v + 3, "IN", 0xffba57, 1);
    }
    if (hasOutputPin(m.type)) {
      rect(u, v, 34, 14, 0x183135, .96);
      label(u + 8, v + 3, "OUT", 0x64edfa, 1);
    }
  }
}

static void wirePanel(World &w, const Player &p, int cx, int cy, int height,
                      Cell hit, bool found) {
  constexpr int black = 0x0c191d, cyan = 0x60e2ec, gold = 0xffb655,
                white = 0xfff4de;
  int y = height - 105;
  rect(cx - 308, y, 616, 88, black, .96);
  bool pending = p.lead[1] >= 0;
  label(cx - 290, y + 11,
        pending ? "2  CLICK INPUT A OR B  /  CENTER AUTO"
                : "1  CLICK SOURCE   /   CYAN OUT",
        pending ? gold : cyan);
  label(cx - 290, y + 36,
        pending ? "RMB CANCEL   /   L EXIT" : "RMB REMOVE INPUT   /   L EXIT",
        white);
  static const char *notes[] = {"E SWITCH   Q GATE   /   SIGNAL ONLY",
                                "AIM AT A DEVICE WITHIN 9 BLOCKS",
                                "NO INPUT WIRES HERE",
                                "LAST WIRE REMOVED",
                                "CHOOSE A SWITCH / TIMER / GATE",
                                "CHOOSE A GATE / LAMP / MACHINE",
                                "INPUT FULL / RMB CANCEL THEN REMOVE",
                                "TOO FAR / LIMIT 16 BLOCKS",
                                "ALREADY CONNECTED",
                                "FEEDBACK LOOP BLOCKED",
                                "CONNECTED / E TOGGLE SWITCH"};
  label(cx - 290, y + 61, notes[clamp(p.feedback, 0, 10)],
        p.feedback == 10 ? cyan : gold);
  if (found && w.machines.contains(hit)) {
    auto &m = w.machines.at(hit);
    string line = machineInfo(m);
    if (m.type == Logic) {
      for (int idx : {0, 1}) {
        string state = "--";
        for (int k = 0; k < int(m.sources.size()); k++)
          if (m.pin(k) == idx && w.machines.contains(m.sources[k]))
            state = w.machines.at(m.sources[k]).active ? "ON" : "OFF";
        line += string(idx ? " / B " : " / A ") + state;
      }
    } else if (hasInputPin(m.type))
      line += " / IN " + to_string(m.sources.size()) + "/" +
              to_string(m.type == Logic ? 2 : 1);
    int l = int(line.size()) * 6;
    rect(cx - l - 10, y - 37, l * 2 + 20, 30, black, .95);
    label(cx - l, y - 29, line, white);
  }
}

static void inventory(const Player &p, int selected, int width, int height) {
  int ink = 0x0d1719, dim = 0x91a6a3, cream = 0xf6efd9, gold = 0xffb64e,
      green = 0x89d6ab;
  rect(0, 0, width, height, 0x050b0d, .62);
  float scale = min({1.f, width / 940.f, height / 550.f});
  glPushMatrix();
  glTranslatef(width / 2.f - 450 * scale, height / 2.f - 248 * scale, 0);
  glScalef(scale, scale, 1);
  rect(0, 0, 900, 496, ink, .98);
  rect(0, 0, 900, 4, gold);
  label(24, 22, "FIELD INVENTORY", cream, 3);
  label(684, 27, "I / ESC   CLOSE", dim);
  rect(22, 66, 856, 1, 0x34494b);
  label(24, 84, "PACK", gold);
  label(320, 84,
        selected >= Door    ? "HOME 3/3"
        : selected >= Solar ? "UTILITIES 2/3"
                            : "WORKSHOP 1/3",
        gold);
  label(514, 84, "BUILD COST", dim);
  label(789, 84, "KITS", dim);
  int i = 0;
  for (int b : {Soil, Rock, Log, Plank, Brick, IronOre, Sand, Ingot, Plate}) {
    int y = 118 + 25 * i;
    rect(25, y, 14, 14,
         b < Ingot    ? palette[b]
         : b == Ingot ? 0xdad1bb
                      : 0x829aa5);
    label(50, y, to_string(++i) + "  " + blockNames[b],
          p.in.slot == b ? gold : cream);
    label(212, y, to_string(p.bag[b]), green);
  }
  label(24, 353, "MEAT " + to_string(p.meat) + "  MEALS " + to_string(p.meals),
        gold);
  label(24, 375, "BERRIES " + to_string(p.berries), 0xf19470);
  label(24, 399, "SEEDS   " + to_string(p.seeds), green);
  label(24, 423, "WATER   " + to_string(p.flask) + "/3", 0x83cee8);
  rect(285, 80, 1, 358, 0x34494b);
  int first = selected >= Door ? Door : selected >= Solar ? Solar : Generator;
  for (int b = first; b < (first == Door    ? Count
                           : first == Solar ? Door
                                            : Crate + 1);
       b++) {
    int y = 114 + 27 * (b - first);
    auto r = recipes[b - Generator];
    int kits = min(p.bag[r.firstItem] / r.firstCount,
                   p.bag[r.secondItem] / r.secondCount);
    if (b == selected) {
      rect(306, y - 6, 570, 26, 0x34423d);
      rect(306, y - 6, 4, 26, gold);
    }
    rect(322, y, 14, 14, finishes[b - Generator]);
    label(349, y, blockNames[b], b == selected ? gold : cream);
    label(514, y, cost(b), kits ? cream : dim);
    label(798, y, p.creative ? "FREE" : to_string(kits),
          (kits || p.creative) ? green : dim);
  }
  label(320, 391, recipes[selected - Generator].description, gold);
  label(320, 419, "ARROWS PAGE/ROW  ENTER EQUIP  RMB BUILD", cream);
  rect(22, 452, 856, 1, 0x34494b);
  label(24, 467, "E LOAD    T TAKE    Q TURN BELT    M MUTE    N NEXT TRACK",
        dim);
  glPopMatrix();
}

// First-person view model of the held tool, plus the flash of its last shot.
static void arcadeView(const Player &p, int clock, Tool tool) {
  static int last = -1, birth = 0;
  static Cue kind = Cue::None; // weapon flash being drawn, if any
  static Cell hit;
  if (last != p.serial) {
    if (last != -1 &&
        (p.fx == Cue::Pulse || p.fx == Cue::Nova || p.fx == Cue::Blast)) {
      birth = clock;
      kind = p.fx;
      hit = p.impact;
    }
    last = p.serial;
  }
  double t = ((clock - birth + 72000) % 72000) / 60.;
  auto accent = [](Cue v) {
    return v == Cue::Pulse ? 0x64f4ff : v == Cue::Nova ? 0xcb95ff : 0xff9944;
  };
  if (t >= .55)
    kind = Cue::None;
  if (kind != Cue::None && t < .55) {
    double x = hit[0] + .5, y = hit[1] + .5, z = hit[2] + .5;
    if (t < .1) {
      color(accent(kind));
      glLineWidth(3);
      glBegin(GL_LINES);
      glVertex3d(p.x + .3 * cos(p.in.yaw), p.y + 1.36,
                 p.z + .3 * sin(p.in.yaw));
      glVertex3d(x, y, z);
      glEnd();
      glLineWidth(1);
    }
    for (int i = 0; i < 32; i++) {
      double a = i * 2.4,
             r = (kind == Cue::Blast ? 9 : 4) * t * (.6 + .35 * cos(i * 3.)),
             s = .12 * (1 - t / .55);
      box(x + r * cos(a), y + r * sin(i * 7.) - 3 * t * t, z + r * sin(a), s, s,
          i % 3 ? accent(kind) : 0xffefce);
    }
  }
  if (tool == Tool::None)
    return;
  glClear(GL_DEPTH_BUFFER_BIT);
  glPushMatrix();
  glLoadIdentity();
  glTranslated(.31, -.29, -.61 + (kind != Cue::None && t < .14 ? .045 : 0));
  glRotated(17, 0, 1, 0);
  if (tool == Tool::Knife) {
    part(0, -.20, 0, .06, .23, .055, 0x805637);
    part(0, .02, 0, .12, .03, .055, 0xb2a18e);
    color(0xacc8cd);
    glBegin(GL_QUADS);
    glVertex3d(-.04, .04, 0);
    glVertex3d(.04, .04, 0);
    glVertex3d(.035, .23, 0);
    glVertex3d(-.038, .31, 0);
    glEnd();
  } else if (tool == Tool::CometRocket || tool == Tool::EmberRocket) {
    int c = tool == Tool::CometRocket ? 0x72faff : 0xff974d;
    for (int i = 0; i < 10; i++) {
      glRotated(36, 0, 0, 1);
      part(0, .125, 0, .087, .036, .58, i % 2 ? 0x44474b : 0x35343a);
      part(0, .161, -.18, .078, .018, .082, c);
      part(0, .161, .18, .078, .017, .046, c);
    }
    part(0, -.11, .28, .24, .22, .044, 0x192125);
    part(0, -.03, .31, .12, .06, .02, c);
  } else if (tool == Tool::BlastOrb) {
    for (int i = 0; i < 3; i++) {
      glRotated(57, 1, 1, 0);
      part(0, -.066, 0, .13, .132, .13, i == 1 ? 0xf8b144 : 0x67422d);
    }
  } else {
    part(0, -.12, 0, .17, .18, .39, 0x293539);
    part(0, .06, .03, .156, .064, .28, 0xc5c7ae);
    int c = accent(tool == Tool::Pulse ? Cue::Pulse : Cue::Nova);
    part(0, .035, 0, .181, .028, .34, c);
    for (int i = 0; i < (tool == Tool::Pulse ? 2 : 4); i++)
      part(0, -.055, -.19 - i * .042, .135, .135, .028, c);
    part(0, -.025, .20, .095, .055, .025, c);
  }
  glPopMatrix();
}

static void survivor(const string &name, const Player &b, int clock) {
  struct Gait {
    double x = 0, z = 0, phase = 0;
    int moved = -100;
  };
  static map<string, Gait> gait;
  auto &s = gait[name];
  double dist = hypot(s.x - b.x, s.z - b.z);
  if (dist > .001) {
    s.moved = clock;
    s.phase += min(.7, dist) * 3.3;
    s.x = b.x;
    s.z = b.z;
  }
  double arm = clock - s.moved < 10 ? sin(s.phase) * 30 : 0;
  glPushMatrix();
  glTranslated(b.x, b.y, b.z);
  glRotated(-b.in.yaw * 57.29578, 0, 1, 0);
  part(0, .74, 0, .51, .66, .36, 0xb9713e);
  part(0, .75, 0, .55, .12, .4, 0x3f3934);
  part(0, .94, .22, .43, .44, .21, 0x40514a);
  for (int side : {-1, 1}) {
    glPushMatrix();
    glTranslated(side * .14, .77, 0);
    glRotated(side * arm, 1, 0, 0);
    part(0, -.64, 0, .22, .64, .24, 0x414845);
    part(0, -.77, -.04, .23, .16, .34, 0x282723);
    glPopMatrix();
    glPushMatrix();
    glTranslated(side * .335, 1.35, 0);
    glRotated(-side * arm, 1, 0, 0);
    part(0, -.48, 0, .15, .5, .25, 0x97502f);
    part(0, -.65, 0, .15, .18, .2, 0x342c27);
    glPopMatrix();
  }
  glTranslated(0, 1.43, 0);
  glRotated(b.in.pitch * 36, 1, 0, 0);
  part(0, 0, 0, .37, .31, .38, 0xb18b69);
  part(0, .105, -.2, .39, .116, .06, 0x172b31);
  part(0, .22, 0, .43, .14, .45, 0x44504a);
  glPopMatrix();
}

static bool reduced = false;
void setWeather(bool low) { reduced = low; }
void draw(Game &g, string id, int width, int height, bool help, int menu,
          Tool tool, bool titleView, const Frontend *panel) {
  static map<ChunkKey, GLuint> lists;
  static bool selecting = false;
  // Leaving the title view: rebuild every chunk for the new world.
  if (selecting && !titleView) {
    for (auto &[key, list] : lists)
      glDeleteLists(list, 1);
    lists.clear();
  }
  selecting = titleView;
  if (!tex[1])
    textures();
  auto &w = g.w;
  auto &p = g.people.at(id);
  ChunkKey center = chunkOf(p.feet());
  erase_if(lists, [&](auto &e) {
    auto k = e.first;
    if (w.staleChunks.contains(k) || abs(k[0] - center[0]) > 4 ||
        abs(k[1] - center[1]) > 4) {
      glDeleteLists(e.second, 1);
      return true;
    }
    return false;
  });
  w.staleChunks.clear();
  w.unloadFarChunks(center, 5);
  int budget = 3;
  for (int r = 0; r <= 4 && budget; r++)
    for (int i = -r; i <= r && budget; i++)
      for (int j = -r; j <= r && budget; j++) {
        ChunkKey k{center[0] + i, center[1] + j};
        if (!lists.contains(k)) {
          lists[k] = compileChunk(w, k);
          budget--;
        }
      }
  bool under = w.swimming(p.x, p.y, p.z) && p.y + 1.6 < 17;
  Atmosphere sky(g.clock, reduced, under);
  float light = sky.light;
  double rain = sky.rain;
  auto &fog = sky.fog;
  glViewport(0, 0, width, height);
  glClearColor(fog[0], fog[1], fog[2], 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glDisable(GL_DEPTH_TEST);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  double dx = .065 * width / height;
  glFrustum(-dx, dx, -.065, .065, .09, 100);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  const bool chase = p.helm >= 0 && w.chase;
  auto zone = w.biome(floor(p.x), floor(p.z));
  bool snow = w.snowy(floor(p.x), floor(p.z), w.height(floor(p.x), floor(p.z)));
  string region = w.biomes ? regionNames[int(zone)] : "VALLEY";
  double yaw = p.in.yaw + (p.helm >= 0 ? w.ships[p.helm].yaw : 0);
  double pitch = chase ? clamp(p.in.pitch - .39, -1.48, -.15) : p.in.pitch;
  Player eye = p;
  if (chase) {
    // Orbit the hull center, raising the camera above intersecting terrain.
    eye.x -= 34 * sin(yaw) * cos(pitch);
    eye.z += 34 * cos(yaw) * cos(pitch);
    eye.y += 5 - 34 * sin(pitch);
    while (eye.y < 64 &&
           w.get({int(floor(eye.x)), int(floor(eye.y + 1)), int(floor(eye.z))}))
      eye.y++;
    pitch = atan2(p.y + 5 - eye.y, hypot(eye.x - p.x, eye.z - p.z)) - .065;
  }
  glRotated(-pitch * 57.29578, 1, 0, 0);
  glRotated(yaw * 57.29578, 0, 1, 0);
  if (!under)
    sky.draw();
  glTranslated(-eye.x, -eye.y - 1.6, -eye.z);
  glEnable(GL_DEPTH_TEST);
  glEnable(GL_FOG);
  glFogi(GL_FOG_MODE, GL_LINEAR);
  glFogfv(GL_FOG_COLOR, fog);
  glFogf(GL_FOG_START, under ? 0 : 14 - 9 * rain);
  glFogf(GL_FOG_END, under ? 9 : (chase ? 95 : 62) - 28 * rain);
  glEnable(GL_TEXTURE_2D);
  glEnable(GL_LIGHTING);
  float ambient[] = {light, light, light, 1};
  glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
  glEnable(GL_COLOR_MATERIAL);
  for (auto &[k, list] : lists)
    glCallList(list);
  glDisable(GL_TEXTURE_2D);
  if (!under)
    skyTraffic(g, p, g.clock);
  glFogf(GL_FOG_START, under ? 0 : 14 - 9 * rain);
  glFogf(GL_FOG_END, under ? 9 : (chase ? 95 : 62) - 28 * rain);
  wildlife(w, p, g.clock);
  if (w.rivers)
    riverSurface(w, p, g.clock);
  glDisable(GL_LIGHTING);
  glDisable(GL_COLOR_MATERIAL);
  machinery(w, p, g.clock);
  wires(w, p, g.clock, tool == Tool::Wiring);
  for (auto &[name, b] : g.people)
    if (name != id && b.helm < 0)
      survivor(name, b, g.clock);
  if (!reduced && rain && !under && !w.sheltered(p.feet()))
    rainLines(eye, g.clock, rain, snow);
  glDisable(GL_FOG);
  if (!titleView && tool != Tool::Wiring)
    arcadeView(p, g.clock, tool);
  Cell hit, q;
  bool found = p.helm < 0 && p.target(w, hit, q,
                                      tool == Tool::Wiring              ? 9
                                      : tool != Tool::None || titleView ? 32
                                                                        : 5);
  if (found && !isNatural(w.get(hit)) && w.get(hit) != Log &&
      w.get(hit) != PineLeaves && w.get(hit) < Sprout) {
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    box(hit[0] - .004, hit[1] - .004, hit[2] - .004, 1.008, 1.008, 0xffdb89);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
  }
  glDisable(GL_DEPTH_TEST);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0, width, height, 0, -1, 1);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  int cx = width / 2, cy = height / 2, ink = 0x111b1d, cream = 0xfff4d8,
      gold = 0xffb64e;
  if (panel) {
    panel->draw(width, height);
    glDisable(GL_BLEND);
    return;
  }
  if (p.helm >= 0) {
    auto &s = w.ships[p.helm];
    // Project the simulated terrain selection through either camera.
    if (p.creative && !menu) {
      Cell contact;
      if (p.fluxContact(w, contact)) {
        double x = contact[0] + .5 - eye.x, y = contact[1] + .5 - eye.y - 1.6,
               z = contact[2] + .5 - eye.z;
        double f = x * sin(yaw) - z * cos(yaw),
               depth = f * cos(pitch) + y * sin(pitch);
        if (depth > .1) {
          double scale = height * .045 / (.065 * depth);
          int u = cx + scale * (x * cos(yaw) + z * sin(yaw)),
              v = cy - scale * (y * cos(pitch) - f * sin(pitch));
          for (int d : {-1, 1}) {
            rect(u - 5, v + 9 * d, 11, 2, 0x52ffdc);
            rect(u + 9 * d, v - 5, 2, 11, 0x52ffdc);
          }
        }
      }
    }
    auto bearing = [](double a) {
      int deg = (int(round(a * 57.29578)) % 360 + 360) % 360;
      return to_string(deg + 1000).substr(1);
    };
    // Riveted windscreen frame with separate course and view bearings.
    if (!chase)
      for (int x : {0, width - 18}) {
        rect(x, 0, 18, height, 0x302f29);
        rect(x + 4, 0, 10, height, 0x5b5141);
        for (int j = 23; j < height; j += 58)
          rect(x + 7, j, 4, 4, 0xb8a57e);
      }
    if (!chase)
      rect(0, 0, width, 8, 0x3b392e);
    rect(cx - 197, 8, 394, 46, ink, .93);
    label(cx - 181, 23,
          "HELM 0" + to_string(p.helm + 1) + "  HDG " + bearing(s.yaw) +
              "  LOOK " + bearing(s.yaw + p.in.yaw),
          gold);
    rect(0, height - 90, width, 90, ink, .94);
    rect(0, height - 94, width, 4, 0xb59259);
    label(34, height - 76,
          "X " + to_string(int(floor(s.x))) + "   Z " +
              to_string(int(floor(s.z))) + "   ALT " + to_string(int(s.y)) +
              "   HP " + to_string(int(p.health)) + "   " + region,
          0x87e4ca);
    label(34, height - 51,
          "W/S DRIVE   A/D TURN   SPACE/CTRL LIFT   MOUSE LOOK", cream);
    string status = chase ? "F1 COCKPIT  F4 EXIT" : "F1 CHASE  F4 EXIT";
    if (p.creative)
      status += "  LMB FLUX CANNON";
    if (w.raids)
      status += w.dropDelay
                    ? "    RECHARGE " + to_string((w.dropDelay + 59) / 60)
                    : "    F6 DROP";
    label(34, height - 26, status, gold);
    if (menu)
      inventory(p, menu, width, height);
    glDisable(GL_BLEND);
    return;
  }
  int dock = p.nearbyShip(w);
  if (dock >= 0 && tool == Tool::None && !titleView && !menu &&
      (width > 840 || !help)) {
    bool busy = any_of(g.people.begin(), g.people.end(),
                       [&](auto &kv) { return kv.second.helm == dock; });
    rect(cx - 136, 18, 272, 32, ink, .92);
    label(cx - 124, 27,
          (busy ? "AIRSHIP IN USE  0" : "F4 BOARD AIRSHIP 0") +
              to_string(dock + 1),
          gold);
  }
  if (tool == Tool::Wiring) {
    rect(20, 20, 236, 160, ink, 1);
    label(36, 35, "WIRING", cream, 3);
    label(36, 73, "OUT   CYAN", 0x60e2ec);
    label(36, 101, "IN    AMBER", gold);
    label(36, 133, "LIVE  GREEN", 0x54ebb6);
    rect(cx - 10, cy - 1, 20, 2, cream);
    rect(cx - 1, cy - 10, 2, 20, cream);
    deviceTags(w, p, cx, cy);
    wirePanel(w, p, cx, cy, height, hit, found);
    glDisable(GL_BLEND);
    return;
  }
  rect(20, 20, 236, 59, ink, .88);
  rect(20, 20, 5, 59, gold);
  label(36, 29, "ASHLINE", cream, 3);
  auto [x, y, z] = p.feet();
  label(36, 57, to_string(x) + " / " + to_string(y) + " / " + to_string(z),
        gold);
  const int compact = height < 550;
  int row = compact ? 15 : 21;
  rect(20, 79, 236, 4 * row + 14, ink, .8);
  auto meter = [&](int i, string name, double value, int tint) {
    int t = 88 + i * row;
    label(34, t, name, cream, compact ? 1 : 2);
    rect(101, t + 2, 100, 8, 0x354345);
    rect(101, t + 2, clamp(value, 0., 100.), 8, value < 20 ? 0xff5036 : tint);
    label(210, t, to_string(int(ceil(value))), cream, compact ? 1 : 2);
  };
  meter(0, "HP", p.health, 0xf27352);
  meter(1, "FOOD", p.food, 0xe4b750);
  meter(2, "WATER", p.water, 0x69cee3);
  meter(3, "STA", p.energy, 0x94bd72);
  int strip = height - 127;
  rect(cx - 252, strip, 501, 29, ink, .88);
  label(cx - 238, strip + 7, "F EAT " + to_string(p.berries), 0xff9773);
  label(cx - 95, strip + 7, "R DRINK " + to_string(p.flask) + "/3", 0x82def0);
  label(cx + 93, strip + 7, "G SEEDS " + to_string(p.seeds), 0xc7dd85);
  string warning = p.notice       ? "RESPAWNED / HALF SUPPLIES LOST"
                   : p.water < 20 ? "LOW WATER / FIND BLUE PUMP"
                   : p.food < 20  ? "LOW FOOD / FIND RED BERRIES"
                   : p.energy < 2 ? "EXHAUSTED / REST"
                                  : "";
  if (!warning.empty()) {
    int half = warning.size() * 6;
    rect(cx - half - 10, strip - 35, 2 * half + 20, 27, ink, .9);
    label(cx - half, strip - 28, warning, 0xff986f);
  }
  rect(cx - 9, cy - 1, 18, 2, cream);
  rect(cx - 1, cy - 9, 2, 18, cream);
  Animal animal;
  if (tool == Tool::Knife && p.findAnimal(w, 3, animal)) {
    rect(cx - 138, cy + 22, 276, 28, ink, .92);
    label(cx - 124, cy + 29, animal.dead ? "LMB HARVEST MEAT" : "LMB HUNT",
          cream);
  } else if (found) {
    int type = w.get(hit);
    string n = blockNames[type];
    if (type == Pump)
      n = "E  DRINK + REFILL";
    if (type == Berry)
      n = "E  HARVEST BERRIES";
    if (type == Grass || type == Soil)
      n = p.creative     ? "G  PLANT / P  PUMP"
          : p.seeds == 0 ? "NEED SEEDS / P PUMP"
          : p.flask == 0 ? "NEED WATER / P PUMP"
                         : "G  PLANT / P  PUMP";
    if (isMachine(type)) {
      n = machineInfo(w.machines.at(hit));
      string hints = type == Door        ? "E OPEN/CLOSE Q ROTATE"
                     : type == Window    ? "Q ROTATE"
                     : type == Bench     ? "E REST  Q ROTATE"
                     : type == Switch    ? "E TOGGLE"
                     : type == Logic     ? "Q CHANGE GATE"
                     : type == Sequencer ? "Q STEP  E TOGGLE BIT"
                     : type == Tank      ? "E REFILL"
                     : type == Ramp      ? "Q ROTATE"
                     : type >= Solar     ? "LMB DISMANTLE"
                     : type == Belt      ? "Q TURN  T TAKE"
                     : type == Generator ? "E ADD LOG  T TAKE"
                     : type == Crate     ? "E LOAD SELECTED  T TAKE"
                     : type == Press     ? "E LOAD INGOT  T TAKE"
                     : type == Furnace   ? "E LOAD ORE  T TAKE"
                                         : "T TAKE  LMB DISMANTLE";
      rect(cx - 160, cy + 49, 320, 27, ink, .9);
      label(cx - int(hints.size()) * 6, cy + 55, hints, gold);
      const auto &device = w.machines.at(hit);
      if (!compact && type == Sequencer) {
        rect(cx - 160, cy + 76, 320, 34, ink, .9);
        for (int i = 0; i < 4; i++) {
          int l = cx - 148 + i * 75;
          rect(l, cy + 82, 70, 14,
               device.charge & (1 << i) ? 0x72d0b1 : 0x46555a);
          if (device.dir == i)
            rect(l, cy + 98, 70, 3, gold);
          if (i == g.clock / 60 % 4)
            rect(l + 31, cy + 85, 8, 8, cream);
        }
      } else if (!compact &&
                 (type == Tank || type == Battery || type == Generator ||
                  type == Crate || type == Furnace || type == Press)) {
        int cap = type == Tank        ? 24
                  : type == Battery   ? 120
                  : type == Generator ? 60
                  : type == Crate     ? 64
                                      : 16;
        int value = type == Tank || type == Battery || type == Generator
                        ? device.charge
                        : device.stock;
        rect(cx - 160, cy + 76, 320, 14, ink, .95);
        rect(cx - 152, cy + 78, 304, 6, 0x3d5054);
        rect(cx - 152, cy + 78, 304 * value / cap, 6,
             type == Tank ? 0x69cee3 : 0x78d6a9);
      }
    }
    int half = 6 * n.size();
    rect(cx - half - 9, cy + 22, half * 2 + 18, 26, ink, .85);
    label(cx - half, cy + 28, n, cream);
  }
  for (int i = 1; i <= 7; i++) {
    int b = i == 7 ? Sand : i;
    int l = cx - 252 + (i - 1) * 72, t = height - 92;
    bool active = p.in.slot == b;
    rect(l, t, 69, 70, ink, .89);
    rect(l, t, 69, 3, active ? gold : 0x61716b);
    rect(l + 8, t + 11, 18, 18, palette[b]);
    label(l + 35, t + 13, to_string(p.bag[b]), cream);
    label(l + 6, t + 41, blockNames[b], active ? gold : cream);
    label(l + 6, t + 59, to_string(i), cream, 1);
  }
  if (tool != Tool::None) {
    rect(cx - 155, strip - 36, 310, 28, ink, .91);
    label(cx - 139, strip - 29,
          tool == Tool::Knife         ? "FIELD KNIFE / 1-7 EXIT"
          : tool == Tool::CometRocket ? "COMET ROCKET"
          : tool == Tool::EmberRocket ? "EMBER ROCKET"
          : tool == Tool::Pulse       ? "PULSE / 1-7 UNEQUIP"
          : tool == Tool::Nova        ? "NOVA / 1-7 UNEQUIP"
                                      : "BLAST ORB / 1-7 UNEQUIP",
          gold);
  } else if (isMachine(p.in.slot) || p.in.slot >= Ingot) {
    string n = blockNames[p.in.slot];
    if (isMachine(p.in.slot) && p.creative)
      n += " / RMB BUILD FREE";
    else if (isMachine(p.in.slot))
      n += (p.affordable(p.in.slot) ? " / RMB BUILD / " : " / NEED / ") +
           cost(p.in.slot);
    else
      n += " / " + to_string(p.bag[p.in.slot]) + " / E STORE";
    int half = 6 * n.size();
    rect(cx - half - 10, strip - 35, half * 2 + 20, 28, ink, .95);
    label(cx - half, strip - 28, n, gold);
  }
  rect(20, 92 + 4 * row, 236, 29, ink, .88);
  label(34, 99 + 4 * row, "I  INVENTORY", gold);
  rect(20, 121 + 4 * row, 236, 26, ink, .89);
  label(34, 127 + 4 * row,
        p.creative        ? "F2  CREATIVE ON"
        : w.allowCreative ? "F2  SURVIVAL"
                          : "SURVIVAL LOCKED",
        p.creative ? 0x76eaca : cream);
  if (p.creative && height > 480) {
    rect(20, 147 + 4 * row, 236, 56, ink, .89);
    label(34, 155 + 4 * row, "SPACE/CTRL FLY", cream);
    label(34, 178 + 4 * row, "Z X V  0 ROCKET", gold);
  }
  if (height > 580) {
    int min = (720 + g.clock / 50) % 1440;
    auto num = [](int v) { return (v < 10 ? "0" : "") + to_string(v); };
    rect(20, 233 + 4 * row, 236, 27, ink, .9);
    label(34, 240 + 4 * row,
          num(min / 60) + "." + num(min % 60) + "  " +
              (snow && rain > .06 ? "SNOW" : weatherName(g.clock)),
          cream);
  }
  if (height > 650) {
    rect(20, 288 + 4 * row, 236, 28, ink, .9);
    label(34, 295 + 4 * row, region, 0xa6efd8);
  }
  if (height > 630) {
    rect(20, 260 + 4 * row, 236, 28, ink, .9);
    label(34, 267 + 4 * row, p.meals ? "Y COOK  U EAT" : "K KNIFE  Y COOK",
          gold);
  }
  if (height > 535) {
    rect(20, 204 + 4 * row, 236, 28, ink, .9);
    label(34, 211 + 4 * row, "L   WIRING", 0x60e2ec);
  }
  if (help) {
    int l = width - 310;
    rect(l, 20, 290, compact ? 166 : 279, ink, .86);
    label(l + 14, 34, "FIELD GUIDE     H HIDE", gold);
    int t = compact ? 54 : 62;
    for (auto line :
         {"WASD MOVE  SPACE JUMP", "LMB MINE   RMB BUILD",
          "1-7 SELECT  ESC EXIT", "C  1 LOG  / 4 PLANK", "B  2 ROCK / 2 BRICK",
          "SHIFT SPRINT", "E  HARVEST OR REFILL", "G  SEED + WATER",
          "P  4 ROCK + 2 IRON", "K KNIFE  Y COOK", "U EAT MEAL"}) {
      label(l + 14, t, line, cream, compact ? 1 : 2);
      t += compact ? 11 : 21;
    }
  }
  if (help && height > 480) {
    int top = compact ? 189 : 302;
    rect(width - 310, top, 290, 76, ink, .89);
    label(width - 296, top + 7, "AIRSHIPS   X / Z", gold);
    for (int i = 0; i < int(w.ships.size()); ++i) {
      auto &s = w.ships[i];
      label(width - 296, top + 29 + i * 21,
            "0" + to_string(i + 1) + "  " + to_string(int(floor(s.x))) + " / " +
                to_string(int(floor(s.z))),
            cream);
    }
  }
  if (w.swimming(p.x, p.y, p.z)) {
    rect(cx - 142, 18, 284, 30, ink, .86);
    label(cx - 125, 26, "SPACE SURFACE / CTRL", 0x89ddf2);
  }
  if (menu)
    inventory(p, menu, width, height);
  glDisable(GL_BLEND);
}
