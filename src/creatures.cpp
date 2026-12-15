#include "player.hpp"
#include <SDL3/SDL_opengl.h>
#include <random>
using namespace std;
namespace {
using V = Point;
V plus(V a, V b) {
  for (int i = 0; i < 3; i++)
    a[i] += b[i];
  return a;
}
V mul(V a, double s) {
  for (auto &v : a)
    v *= s;
  return a;
}
V cross(V a, V b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
          a[0] * b[1] - a[1] * b[0]};
}
V norm(V a) { return mul(a, 1. / max(.0001, hypot(a[0], a[1], a[2]))); }
void coat() {
  static GLuint tex = 0;
  glEnable(GL_TEXTURE_2D);
  if (tex) {
    glBindTexture(GL_TEXTURE_2D, tex);
    return;
  }
  mt19937 rng(219);
  unsigned char bytes[64 * 64 * 3];
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      int index = 3 * (y * 64 + x);
      int v = 158 + rng() % 87 + 13 * sin(x * .31 + y * .26) + 9 * cos(y * .72);
      bytes[index] = min(v + 10, 255);
      bytes[index + 1] = min(v, 255);
      bytes[index + 2] = min(v - int(rng() % 15), 255);
    }
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 64, 64, 0, GL_RGB, GL_UNSIGNED_BYTE,
               bytes);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}
// Faceted, tapered sections between animated joints.
void segment(V a, V b, double r, double s, int c, double flatten = 1) {
  V axis = norm(plus(b, mul(a, -1))),
    side = norm(cross(axis, abs(axis[0]) > .9 ? V{0, 1, 0} : V{1, 0, 0})),
    up = cross(side, axis);
  glBegin(GL_QUADS);
  for (int i = 0; i < 10; i++) {
    double angle = (i + .5) * .628319;
    double lighting = .81 + .21 * (side[1] * cos(angle) + up[1] * sin(angle)) +
                      .09 * (side[0] * cos(angle) + up[0] * sin(angle));
    glColor3d((c >> 16) * lighting / 255, ((c >> 8) & 255) * lighting / 255,
              (c & 255) * lighting / 255);
    for (int j = 0; j < 4; j++) {
      bool end = j > 1;
      int k = i + (j == 1 || j == 2);
      double t = k * .62831853;
      auto v = plus(
          end ? b : a,
          mul(plus(mul(side, flatten * cos(t)), mul(up, sin(t))), end ? s : r));
      glTexCoord2d(k * .1, end ? .73 : 0);
      glVertex3dv(v.data());
    }
  }
  glEnd();
}
void deer(const Animal &a, double time) {
  double t = a.dead ? 0 : time;
  int fur = a.id[2] ? 0xb78459 : 0xa6734c;
  double breath = .012 * sin(t * 2.1);
  if (a.dead) {
    glTranslated(0, .24, 0);
    glRotated(88, 0, 0, 1);
    glTranslated(0, -.92, 0);
  }
  segment({0, .99, -.69}, {0, .97, -.46}, 0, .24, fur, 1.23);
  segment({0, .97, -.46}, {0, .95, .17}, .24, .225, fur, 1.23);
  segment({0, .95, .17}, {0, .96, .47}, .225, .216, fur, 1.23);
  segment({0, .96, .47}, {0, 1, .62}, .216, 0, fur, 1.23);
  segment({0, 1.14, -.56}, {0, .92, -.78}, .08, .015, 0xf3d7ac);
  segment({0, .74, -.37}, {0, .74, .35}, .09, .12, 0xd1af80, .6);
  for (int sign : {-1, 1})
    for (int end : {-1, 1}) {
      double stride = .115 * sign * end * sin(t * 4.18879), x = sign * .144,
             z = end * .405;
      V hip{x, 1., z}, knee{x, .52, z - .06 + stride * .47},
          ankle{x, .13, z + stride};
      segment(hip, knee, end < 0 ? .15 : .105, .058, fur, 1.25);
      segment(knee, ankle, .054, .032, 0x825436);
      segment(ankle, {x, .03, z + .02 + stride}, .036, .053, 0x443428);
      segment({x, .036, z + .02 + stride}, {x, .015, z + .09 + stride}, .05,
              .018, 0x271e1b);
    }
  glPushMatrix();
  glTranslated(0, 1.04 + breath, .39);
  glRotated(10 + 32 * pow(.5 + .5 * sin(t * .46), 5), 1, 0, 0);
  segment({0, 0, 0}, {0, .48, .22}, .205, .115, fur, 1.14);
  segment({0, .02, .17}, {0, .43, .32}, .095, .065, 0xd4bb93);
  glTranslated(0, .48, .22);
  glRotated(12 * sin(t * .74), 0, 1, 0);
  segment({0, .01, -.15}, {0, .035, .085}, .083, .132, fur, 1.2);
  segment({0, .035, .085}, {0, -.074, .325}, .132, .069, 0xaf865c);
  segment({0, -.074, .325}, {0, -.068, .375}, .069, .025, 0x231d1c);
  segment({0, -.117, .175}, {0, -.11, .34}, .055, .03, 0xf1d3a0);
  for (double side : {-1., 1.}) {
    segment({side * .065, .095, -.03}, {side * .254, .31, -.096}, .062, .004,
            fur, 1.36);
    segment({side * .115, .071, .108}, {side * .147, .071, .123}, .031, .016,
            0x171313);
    if (a.id[2])
      continue;
    V root{side * .052, .105, .02}, fork{side * .19, .36, -.165};
    segment(root, fork, .033, .022, 0xe1c491);
    segment(fork, {side * .29, .59, .012}, .024, .005, 0xe1c491);
    segment(fork, {side * .166, .53, -.22}, .016, .003, 0xe1c491);
    segment({side * .112, .218, -.063}, {side * .096, .394, .09}, .019, .004,
            0xdab98e);
  }
  glPopMatrix();
}
void bird(const Animal &a, double t) {
  segment({0, 0, -.28}, {0, 0, .12}, .03, .099, 0x363b41);
  segment({0, 0, .12}, {0, .035, .28}, .1, .035, 0x202329);
  segment({0, .035, .28}, {0, .03, .4}, .036, 0, 0x81745a);
  for (double s : {-1., 1.}) {
    double h = a.dead ? 0 : sin(t * 7.33 + a.id[2]) * .21;
    for (int i = 0; i < 6; i++)
      segment({0, 0, .12 - .042 * i}, {s * (.63 - .04 * i), h, .04 - .055 * i},
              .052, .013, i % 2 ? 0x444954 : 0x30363b);
  }
}
} // namespace
void wildlife(World &w, Player &p, int clock) {
  coat();
  for (auto &a : w.wildlife(p.x, p.z, clock)) {
    glPushMatrix();
    glTranslated(a.feet[0], a.feet[1] + (a.bird() && a.dead ? .11 : 0),
                 a.feet[2]);
    glRotated(a.heading * 57.29578, 0, 1, 0);
    if (a.bird())
      bird(a, clock / 60.);
    else {
      double s = a.id[2] ? .84 : 1.;
      glScaled(s, s, s);
      deer(a, clock / 60.);
    }
    glPopMatrix();
  }
  glDisable(GL_TEXTURE_2D);
}
