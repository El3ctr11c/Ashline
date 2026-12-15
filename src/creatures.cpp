#include "game.hpp"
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
// How an animal moves its legs: stride length (metres) and steps per
// second both grow with speed; standing animals barely shift.
struct Gait {
  double stride, phase;
};
Gait gait(const Animal &a, double t) {
  double speed = a.dead ? 0 : a.speed;
  double rate = 2.2 + 1.4 * speed;                       // radians per second
  double seed = a.id[0] * 3.1 + a.id[1] * 1.7 + a.id[2]; // out of step
  return {min(.2, .045 * speed), t * rate + seed};
}

void deer(const Animal &a, double time) {
  double t = a.dead ? 0 : time + a.id[2] * 1.3;
  bool doe = a.id[2] != 0, fawn = a.young();
  int fur = fawn ? 0xc08d5e : doe ? 0xb78459 : 0xa6734c;
  double breath = .012 * sin(t * 2.1);
  Gait g = gait(a, t);
  bool grazing = a.activity == Activity::Grazing && !a.dead,
       fleeing = a.activity == Activity::Fleeing;
  // Running deer bound: the whole body rises and falls with each stride.
  if (fleeing)
    glTranslated(0, .07 * abs(sin(g.phase)), 0);
  if (a.dead) {
    glTranslated(0, .24, 0);
    glRotated(88, 0, 0, 1);
    glTranslated(0, -.92, 0);
  }
  segment({0, .99, -.69}, {0, .97, -.46}, 0, .24, fur, 1.23);
  segment({0, .97, -.46}, {0, .95, .17}, .24, .225, fur, 1.23);
  segment({0, .95, .17}, {0, .96, .47}, .225, .216, fur, 1.23);
  segment({0, .96, .47}, {0, 1, .62}, .216, 0, fur, 1.23);
  // Tail: flicks now and then, and stands straight up (showing its white
  // underside) when the deer runs.
  double flick = fleeing ? 1 : pow(max(0., sin(t * .9)), 30);
  segment({0, 1.14, -.56}, {0, .92 + .38 * flick, -.78 + .1 * flick}, .08, .015,
          flick > .5 ? 0xffffff : 0xf3d7ac);
  segment({0, .74, -.37}, {0, .74, .35}, .09, .12, 0xd1af80, .6);
  // A fawn's white spots along its back.
  if (fawn)
    for (int i = 0; i < 6; i++)
      segment({(i % 2 ? .1 : -.1), 1.17, -.35 + i * .13},
              {(i % 2 ? .1 : -.1), 1.19, -.33 + i * .13}, .035, .035, 0xf2e6cf);
  for (int sign : {-1, 1})
    for (int end : {-1, 1}) {
      // Diagonal legs move together when walking (front-left with
      // back-right); when bounding, front and back pairs move together.
      double pairing = fleeing ? end : sign * end;
      double stride = g.stride * 2.5 * pairing * sin(g.phase), x = sign * .144,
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
  // Head: down to the grass while grazing (lifting it to look around now
  // and then), level while walking, high when alarmed.
  double look = pow(.5 + .5 * sin(t * .46), 5);
  double lower = grazing
                     ? 95 - 80 * pow(max(0., sin(t * .31)), 8) + 4 * sin(t * 6)
                 : fleeing ? -8
                           : 10 + 32 * look * .3;
  glRotated(lower, 1, 0, 0);
  segment({0, 0, 0}, {0, .48, .22}, .205, .115, fur, 1.14);
  segment({0, .02, .17}, {0, .43, .32}, .095, .065, 0xd4bb93);
  glTranslated(0, .48, .22);
  glRotated(12 * sin(t * .74), 0, 1, 0);
  // Ear twitch every few seconds.
  double twitch = 25 * pow(max(0., sin(t * 1.7 + a.id[2])), 40);
  segment({0, .01, -.15}, {0, .035, .085}, .083, .132, fur, 1.2);
  segment({0, .035, .085}, {0, -.074, .325}, .132, .069, 0xaf865c);
  segment({0, -.074, .325}, {0, -.068, .375}, .069, .025, 0x231d1c);
  segment({0, -.117, .175}, {0, -.11, .34}, .055, .03, 0xf1d3a0);
  for (double side : {-1., 1.}) {
    segment({side * .065, .095, -.03},
            {side * .254, .31, -.096 - (side > 0 ? twitch / 200 : 0)}, .062,
            .004, fur, 1.36);
    segment({side * .115, .071, .108}, {side * .147, .071, .123}, .031, .016,
            0x171313);
    if (doe)
      continue; // only the stag has antlers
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
  bool perched = a.activity == Activity::Perched || a.dead;
  t += a.id[2] * .7;
  if (perched && !a.dead) {
    // Hop and peck at the ground: the body tips forward now and then.
    glTranslated(0, .14 + .04 * pow(max(0., sin(t * 3)), 6), 0);
    glRotated(25 * pow(max(0., sin(t * 2.3)), 4), 1, 0, 0);
  }
  segment({0, 0, -.28}, {0, 0, .12}, .03, .099, 0x363b41);
  segment({0, 0, .12}, {0, .035, .28}, .1, .035, 0x202329);
  segment({0, .035, .28}, {0, .03, .4}, .036, 0, 0x81745a);
  if (perched) {
    // Wings folded along the back, legs underneath.
    for (double s : {-1., 1.}) {
      segment({s * .07, .03, .14}, {s * .08, .02, -.25}, .05, .02, 0x30363b);
      segment({s * .03, -.05, .05}, {s * .03, -.14, .07}, .012, .01, 0x81745a);
    }
    return;
  }
  // Flying: flap in bursts, then glide with wings held out.
  double burst = sin(t * .8) > -.2 ? 1 : 0;
  for (double s : {-1., 1.}) {
    double h = burst * sin(t * 9) * .25 + (1 - burst) * .05;
    for (int i = 0; i < 6; i++)
      segment({0, 0, .12 - .042 * i}, {s * (.63 - .04 * i), h, .04 - .055 * i},
              .052, .013, i % 2 ? 0x444954 : 0x30363b);
  }
}
// A rabbit: round body, big hind feet, long ears. It hops: the body
// arcs up and forward and the hind legs kick out behind.
void rabbit(const Animal &a, double time) {
  double t = a.dead ? 0 : time + a.id[2] * 2.1;
  int fur = a.id[2] == 4 ? 0x8f7a63 : 0xa89580, belly = 0xe0d4c0;
  bool moving = a.speed > 0 && !a.dead;
  double hop = moving ? abs(sin(t * (a.speed > 4 ? 9 : 6))) : 0;
  if (a.dead) {
    glTranslated(0, .12, 0);
    glRotated(88, 0, 0, 1);
    glTranslated(0, -.2, 0);
  }
  glTranslated(0, .22 * hop, 0);
  double stretch = .05 * hop; // body lengthens mid-hop
  // Body: big round haunches behind, narrowing to the chest; each piece
  // starts or ends with radius 0 so there are no open ends.
  segment({0, .1, -.2 - stretch}, {0, .19, -.08}, 0, .14, fur);
  segment({0, .19, -.08}, {0, .2, .08}, .14, .1, fur);
  segment({0, .2, .08}, {0, .17, .17 + stretch}, .1, 0, fur);
  segment({0, .08, -.08}, {0, .1, .1}, .0, .07, belly, .7);
  segment({0, .17, -.21 - stretch}, {0, .2, -.27 - stretch}, .05, 0,
          0xf4efe6); // tail
  // Hind legs: folded under when sitting, kicked back when hopping.
  for (double s : {-1., 1.}) {
    V hip{s * .1, .12, -.1}, foot{s * .1, .01 - .04 * hop, -.08 - .18 * hop};
    segment(hip, foot, .06, .03, fur);
    segment(foot, {s * .1, .01, foot[2] + .14}, .03, .02, belly);
    segment({s * .05, .14, .13}, {s * .05, .01, .16 + .08 * hop}, .025, .018,
            fur);
  }
  // Head with twitching nose and long ears (one flops now and then).
  glPushMatrix();
  glTranslated(0, .27, .17 + stretch);
  glRotated(moving ? -10 : 8 * sin(t * .6), 1, 0, 0);
  segment({0, -.01, -.07}, {0, .01, .03}, 0, .075, fur);
  segment({0, .01, .03}, {0, -.02, .12}, .075, 0, fur);
  segment({0, -.015 + .003 * sin(t * 18), .11}, {0, -.015, .125}, .016, 0,
          0x9c6a6a);
  for (double s : {-1., 1.}) {
    segment({s * .04, .025, .045}, {s * .048, .03, .06}, .014, .0, 0x151212);
    double flop = s > 0 ? 40 * pow(max(0., sin(t * .4)), 6) : 0;
    V tip{s * (.05 + flop / 300), .27 - flop / 250, -.08 - flop / 600};
    segment({s * .03, .05, -.02}, tip, .045, .012, fur, .5);
  }
  glPopMatrix();
}
} // namespace
void wildlife(Game &g, const Player &p, double clock) {
  coat();
  for (auto &a : g.w.wildlife(p.x, p.z, int(clock))) {
    glPushMatrix();
    glTranslated(a.feet[0], a.feet[1] + (a.bird() && a.dead ? .11 : 0),
                 a.feet[2]);
    glRotated(a.heading * 57.29578, 0, 1, 0);
    if (a.species() == Species::Bird)
      bird(a, clock / 60.);
    else if (a.species() == Species::Rabbit)
      rabbit(a, clock / 60.);
    else {
      double s = a.young() ? .55 : a.id[2] ? .84 : 1.;
      glScaled(s, s, s);
      deer(a, clock / 60.);
    }
    glPopMatrix();
  }
  glDisable(GL_TEXTURE_2D);
}
