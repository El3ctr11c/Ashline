#include "sky.hpp"
#include <SDL3/SDL_opengl.h>
#include <random>
using namespace std;
constexpr double tau = 6.283185307179586;
Atmosphere::Atmosphere(int tick, int solarTick, bool low, bool submerged)
    : time(solarTick) {
  double elevation = cos(time * tau / 72000);
  day = clamp((elevation + .18) * 2.2, 0., 1.);
  dusk = pow(max(0., 1 - abs(elevation) * 3.), 2);
  rain = rainfall(tick);
  flash =
      !low && thunderstorm(tick) ? max(0., 1 - (tick % 1800) / 18.) * .37 : 0;
  light =
      (.24 + .53 * day + .23 * max(0., elevation)) * (1 - .31 * rain) + flash;
  // Fog (and the horizon) colour: a hazy blue-grey by day, deep blue at
  // night, warm at dusk, flat grey in rain.
  const double night[3] = {.05, .07, .12}, clear[3] = {.55, .61, .65},
               wet[3] = {.40, .43, .46}, sunset[3] = {.28, .10, -.03};
  for (int i = 0; i < 3; i++)
    fog[i] = lerp(night[i], lerp(clear[i], wet[i], rain), day) +
             sunset[i] * dusk * (1 - rain) + flash;
  if (submerged) {
    fog[0] = .1;
    fog[1] = .29;
    fog[2] = .31;
  }
}
static double smooth(double x) { return x * x * (3 - 2 * x); }
static double noise(double x, double z, int size) {
  auto sample = [=](int i, int j) {
    unsigned k = (i & (size - 1)) * 981223u + (j & (size - 1)) * 783113u + 123u;
    k = (k ^ (k >> 16)) * 2246822519u;
    k = (k ^ (k >> 13)) * 3266489917u;
    return ((k ^ (k >> 16)) & 65535) / 65535.;
  };
  int u = floor(x), v = floor(z);
  x = smooth(x - u);
  z = smooth(z - v);
  return lerp(lerp(sample(u, v), sample(u + 1, v), x),
              lerp(sample(u, v + 1), sample(u + 1, v + 1), x), z);
}
static GLuint cloudMap() {
  static GLuint tex = 0;
  if (tex)
    return tex;
  constexpr int Size = 256; // texture width and height
  vector<unsigned char> bytes(Size * Size * 4);
  for (int j = 0; j < Size; j++)
    for (int i = 0; i < Size; i++) {
      double n = 0;
      for (int k = 8; k <= 128; k *= 2)
        n += noise(double(i * k) / Size, double(j * k) / Size, k) * 4. / k;
      auto pix = bytes.data() + (i + j * Size) * 4;
      double shade = clamp(.95 - 1.35 * (n - .57), .57, 1.);
      pix[0] = pix[1] = pix[2] = int(255 * shade);
      pix[3] = int(255 * smooth(clamp((n - .445) * 4.5, 0., 1.)));
    }
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, Size, Size, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, bytes.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  return tex;
}
static void disc(double x, double y, double size) {
  glBegin(GL_TRIANGLE_FAN);
  glVertex3d(x, y, -50);
  for (int i = 0; i <= 48; i++)
    glVertex3d(x + size * cos(i * tau / 48), y + size * sin(i * tau / 48), -50);
  glEnd();
}
// Where the sun or moon is in the sky, as a direction pointing toward it.
// draw() turns a disc at (0, 0, -50) up by `rise` and round by `turn`;
// doing the same to the vector (0, 0, -1) gives the direction.
static void bodyDirection(int time, double out[3]) {
  double angle = time * tau / 72000;
  bool moon = cos(angle) < 0;
  double z = abs(cos(angle)), rise = asin(.6 * z),
         turn = atan2(sin(angle) * (moon ? -1 : 1), .8 * z);
  out[0] = cos(rise) * sin(turn);
  out[1] = sin(rise);
  out[2] = -cos(rise) * cos(turn);
}

void Atmosphere::lightScene() const {
  double elevation = cos(time * tau / 72000);
  double dir[3];
  bodyDirection(time, dir);
  // Sunlight: orange when low, warm white when high, dimmed by rain.
  // Moonlight: faint and blue.
  double sun = clamp(elevation * 4, 0., 1.) * (1 - .75 * rain),
         moon = clamp(-elevation * 4, 0., 1.) * (1 - .8 * rain),
         high = clamp(elevation * 2.5, 0., 1.);
  float diffuse[4] = {float(sun * .85 + moon * .2),
                      float(sun * .85 * lerp(.58, .9, high) + moon * .27),
                      float(sun * .85 * lerp(.32, .74, high) + moon * .45), 1};
  // Ambient: the sky's light, which is what lights the shadow side. Cool
  // blue by day, deep blue at night, purple at dusk, grey in rain.
  float ambient[4] = {
      float(lerp(.09, lerp(.30, .31, rain), day) + .08 * dusk + flash),
      float(lerp(.11, lerp(.34, .32, rain), day) + .03 * dusk + flash),
      float(lerp(.19, lerp(.42, .34, rain), day) + .08 * dusk + flash), 1};
  float position[4] = {float(dir[0]), float(dir[1]), float(dir[2]), 0};
  float none[4] = {0, 0, 0, 1};
  glEnable(GL_LIGHTING);
  glEnable(GL_LIGHT0);
  glEnable(GL_NORMALIZE); // models scaled with glScaled keep unit normals
  glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
  glLightfv(GL_LIGHT0, GL_POSITION, position); // w = 0: a direction
  glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
  glLightfv(GL_LIGHT0, GL_AMBIENT, none);
  glLightfv(GL_LIGHT0, GL_SPECULAR, none);
  glEnable(GL_COLOR_MATERIAL); // vertex colours act as the material
  glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
  glNormal3f(0, 1, 0); // anything drawn without normals faces up
}

void Atmosphere::fireLight(bool lit, double x, double y, double z, int tick) {
  if (!lit) {
    glDisable(GL_LIGHT1);
    return;
  }
  // A point light (w = 1) that fades with distance: brightness is divided
  // by (constant + linear * d + quadratic * d^2).
  float flicker = .85f + .1f * sin(tick * .37f) * sin(tick * .23f) +
                  .05f * sin(tick * 1.9f);
  float position[4] = {float(x), float(y), float(z), 1};
  float diffuse[4] = {1.6f * flicker, .78f * flicker, .32f * flicker, 1};
  float none[4] = {0, 0, 0, 1};
  glLightfv(GL_LIGHT1, GL_POSITION, position);
  glLightfv(GL_LIGHT1, GL_DIFFUSE, diffuse);
  glLightfv(GL_LIGHT1, GL_AMBIENT, none);
  glLightfv(GL_LIGHT1, GL_SPECULAR, none);
  glLightf(GL_LIGHT1, GL_CONSTANT_ATTENUATION, 1);
  glLightf(GL_LIGHT1, GL_LINEAR_ATTENUATION, .25f);
  glLightf(GL_LIGHT1, GL_QUADRATIC_ATTENUATION, .12f);
  glEnable(GL_LIGHT1);
}

void Atmosphere::draw() const {
  // Camera-centered sphere covers every viewing direction, including the poles.
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_TEXTURE_2D);
  glDisable(GL_FOG);
  glShadeModel(GL_SMOOTH);
  for (int j = -16; j < 16; j++) {
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i <= 64; i++)
      for (int k : {j, j + 1}) {
        double b = k * tau / 64, a = i * tau / 64;
        double f = pow(clamp(sin(b) * 1.25, 0., 1.), .64);
        glColor3d(
            // Overhead: a deep, muted blue (grey in rain), near black at night.
            lerp(double(fog[0]), .015 + day * (.12 + .1 * rain) + flash, f),
            lerp(double(fog[1]), .025 + day * (.23 + .03 * rain) + flash, f),
            lerp(double(fog[2]), .06 + day * (.34 - .05 * rain) + flash, f));
        glVertex3d(70 * sin(a) * cos(b), 70 * sin(b), -70 * cos(a) * cos(b));
      }
    glEnd();
  }
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  if (day < 1) {
    mt19937 star(987);
    glPointSize(2);
    glBegin(GL_POINTS);
    for (int i = 0; i < 1450; i++) {
      double a = star() * .00001, b = (star() % 9800) * .0001 + .02;
      glColor4d(.91, .94, 1,
                (1 - day) * (1 - rain) * min(1., b * 4) *
                    (.3 + .7 * (star() % 100) * .01));
      glVertex3d(60 * cos(a) * sqrt(1 - b * b), 60 * b,
                 60 * sin(a) * sqrt(1 - b * b));
    }
    glEnd();
    glPointSize(1);
  }
  double angle = time * tau / 72000;
  bool moon = cos(angle) < 0;
  double z = abs(cos(angle)), yaw = atan2(sin(angle) * (moon ? -1 : 1), .8 * z);
  glPushMatrix();
  glRotated(-yaw * 360 / tau, 0, 1, 0);
  glRotated(asin(.6 * z) * 360 / tau, 1, 0, 0);
  double visible = clamp(z * 7., 0., 1.) * (1 - rain * .91);
  for (int k = 18; k > 0; k--) {
    glColor4d(moon ? .51 : 1., moon ? .69 : .73, moon ? 1. : .34,
              .028 * visible);
    disc(0, 0, 2.5 + k * .47);
  }
  if (moon) {
    glColor4d(.88, .93, .96, visible);
    disc(0, 0, 3.25);
    mt19937 pits(312);
    for (int i = 0; i < 45; i++) {
      double x = (int(pits() % 600) - 300) * .01,
             y = (int(pits() % 600) - 300) * .01, r = .08 + (pits() % 49) * .01;
      if (hypot(x, y) + r > 3.2)
        continue;
      glColor4d(.36, .48, .62, .23 * visible);
      disc(x, y, r);
    }
  } else {
    glColor4d(1, .96, .72, visible);
    disc(0, 0, 2.55);
  }
  glPopMatrix();
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, cloudMap());
  for (int layer = 0; layer < 2; layer++) {
    double drift = time / 72000. * (layer ? 2 : 1);
    for (int j = 0; j < 16; j++) {
      glBegin(GL_TRIANGLE_STRIP);
      for (int i = 0; i <= 80; i++)
        for (int k : {j, j + 1}) {
          double a = tau * i / 80, b = tau * k / 64, h = sin(b),
                 x = sin(a) * cos(b), z = cos(a) * cos(b);
          double scale = (layer ? .17 : .104) / max(.09, h),
                 opacity = clamp((h - .028) * 5., 0., 1.);
          double tone = light * (layer ? .71 : .94);
          glColor4d(tone + .23 * dusk, tone + .06 * dusk, tone + .085,
                    opacity * (layer ? .39 + .52 * rain : .8));
          glTexCoord2d(x * scale + drift, z * scale * 1.42 + .14 * layer);
          glVertex3d(x * 45, h * 45, -z * 45);
        }
      glEnd();
    }
  }
  glDisable(GL_TEXTURE_2D);
  glDisable(GL_BLEND);
}
