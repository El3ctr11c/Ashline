// ===========================================================================
//  creatures.cpp  —  drawing deer, rabbits and birds
// ===========================================================================
//  Where animals are and what they are doing comes from World::wildlife()
//  (field.cpp). This file only draws them.
//
//  Every animal is built from boxes, like a posable figurine, to match the
//  block world. Each body part hangs from a joint: we move the OpenGL
//  matrix to the joint (glTranslated), turn it (glRotated) by an angle
//  that changes over time, and draw the part's boxes relative to it. Parts
//  attached to that part (a head on a neck) are drawn inside the same
//  glPushMatrix/glPopMatrix pair, so they move with it.
//
//  Models face +z, with their feet at y = 0. Sizes are in metres.
#include "game.hpp"
#include <SDL3/SDL_opengl.h>
#include <random>
using namespace std;

namespace {
// --- Drawing boxes
// ------------------------------------------------------------

// A small greyscale noise texture, tinted by each box's colour, so fur and
// feathers have the same chunky pixels as the terrain.
void furTexture() {
  static GLuint tex = 0;
  glEnable(GL_TEXTURE_2D);
  if (tex) {
    glBindTexture(GL_TEXTURE_2D, tex);
    return;
  }
  mt19937 rng(219);
  unsigned char grey[32 * 32];
  for (auto &v : grey)
    v = 205 + rng() % 51; // between 80% and 100% bright
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, 32, 32, 0, GL_LUMINANCE,
               GL_UNSIGNED_BYTE, grey);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

void tint(int c, double shade) {
  glColor3d((c >> 16 & 255) * shade / 255, (c >> 8 & 255) * shade / 255,
            (c & 255) * shade / 255);
}

// A box centred on (x, y, z), w wide (x), h high (y) and d deep (z).
// Faces are shaded by direction, as if lit from above: top brightest,
// bottom darkest. `under` (if given) colours the bottom face instead, for
// pale bellies.
void box(double x, double y, double z, double w, double h, double d, int c,
         int under = -1) {
  constexpr double RepeatsPerMetre = .75; // fur pixels about 4 cm across
  double x0 = x - w / 2, x1 = x + w / 2, y0 = y - h / 2, y1 = y + h / 2,
         z0 = z - d / 2, z1 = z + d / 2;
  struct Face {
    double shade;
    double corner[4][3];
    double size[2]; // face width and height, for texture coordinates
  };
  Face faces[] = {
      {1.00, {{x0, y1, z0}, {x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}}, {w, d}},
      {.55, {{x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}}, {w, d}},
      {.85, {{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}, {w, h}},
      {.70, {{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}}, {w, h}},
      {.78, {{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}}, {d, h}},
      {.78, {{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}}, {d, h}},
  };
  // Offset each box's texture a little so neighbouring boxes differ.
  double shift = x * 7 + y * 13 + z * 5;
  glBegin(GL_QUADS);
  for (int f = 0; f < 6; f++) {
    auto &face = faces[f];
    tint(f == 1 && under >= 0 ? under : c, face.shade);
    double tu = face.size[0] * RepeatsPerMetre,
           tv = face.size[1] * RepeatsPerMetre;
    double uv[4][2] = {{0, 0}, {tu, 0}, {tu, tv}, {0, tv}};
    for (int k = 0; k < 4; k++) {
      glTexCoord2d(uv[k][0] + shift, uv[k][1] + shift * .7);
      glVertex3dv(face.corner[k]);
    }
  }
  glEnd();
}

// Move to a joint at (x, y, z) and turn: pitch about x (positive tips the
// front down), yaw about y, roll about z. Angles in degrees.
void joint(double x, double y, double z, double pitch, double yaw = 0,
           double roll = 0) {
  glTranslated(x, y, z);
  glRotated(yaw, 0, 1, 0);
  glRotated(pitch, 1, 0, 0);
  glRotated(roll, 0, 0, 1);
}

// A wave that is 0 most of the time and briefly rises to 1: for blinks,
// ear flicks, glances.
double nowAndThen(double t, double rate) {
  return pow(max(0., sin(t * rate)), 24);
}

// --- Deer -------------------------------------------------------------------

void deer(const Animal &a, double t) {
  bool stag = a.id[2] == 0, fawn = a.young();
  bool grazing = a.activity == Activity::Grazing && !a.dead,
       fleeing = a.activity == Activity::Fleeing;
  int coat = fawn   ? 0xb47a4c
             : stag ? 0x8e5f3c
                    : 0xa06c45,
      pale = 0xe9dcc4, dark = 0x2a2220, hoof = 0x30261f;
  t += a.id[2] * 1.9; // so the herd does not move in step

  // Legs swing faster and further the faster it goes. Walking, diagonal
  // pairs move together; bounding, the front pair then the back pair.
  double speed = a.dead ? 0 : a.speed;
  double phase = t * (2.5 + 1.3 * speed);
  double swing = min(32., 9 * speed);
  if (!a.dead)
    glTranslated(0, fleeing ? .08 * abs(sin(phase)) : 0, 0);

  // Body: a barrel, with a deeper chest in front and haunches behind.
  box(0, .98, 0, .40, .40, .90, coat, pale);
  box(0, 1.0, .33, .44, .46, .34, coat, pale);
  box(0, 1.0, -.32, .42, .44, .32, coat, pale);
  if (fawn) // spots along the back
    for (int i = 0; i < 8; i++)
      box(i % 2 ? .11 : -.11, 1.205, -.36 + i * .1, .06, .02, .06, pale);

  // Legs: upper leg from the hip or shoulder, lower leg from the knee.
  for (int side : {-1, 1})
    for (int end : {-1, 1}) { // -1 back, +1 front
      bool firstPair = fleeing ? end > 0 : side * end > 0;
      double angle = swing * sin(phase + (firstPair ? 0 : M_PI));
      glPushMatrix();
      joint(side * .14, .9, end * .34, angle);
      box(0, -.18, 0, .12, .38, end < 0 ? .17 : .13, coat);
      // Back legs bend backwards at the hock, front ones forwards.
      double bend = end < 0 ? -15 - max(0., angle) * .6 : 5 + max(0., -angle);
      joint(0, -.36, 0, bend);
      box(0, -.22, 0, .07, .44, .07, coat);
      box(0, -.46, .01, .08, .06, .1, hoof);
      glPopMatrix();
    }

  // Tail: flicks now and then; stands up, white side out, when running.
  {
    double lift = fleeing ? 1 : nowAndThen(t, .8);
    glPushMatrix();
    // Pitch -70 hangs it down behind; +60 holds it up.
    joint(0, 1.14, -.48, -70 + 130 * lift);
    box(0, 0, -.07, .1, .05, .16, lift > .5 ? pale : coat, pale);
    glPopMatrix();
  }

  // Neck and head. Grazing: head down to the grass, lifting now and then
  // to look round. Walking: held forward. Running: up high.
  double look = grazing ? nowAndThen(t, .35) : 0;
  // Angles are how far the neck leans forward from upright (degrees),
  // and how far the nose points below level.
  double neck = a.dead    ? 40
                : grazing ? 95 - 60 * look + 3 * sin(t * 7)
                : fleeing ? 10
                          : 35,
         nose = grazing ? 70 - 55 * look : 15;
  glPushMatrix();
  joint(0, 1.1, .45, neck);
  box(0, .24, .02, .2, .52, .22, coat);
  box(0, .24, .1, .14, .4, .08, pale); // pale throat
  // The head's own angle undoes the neck's lean, then adds the nose's.
  joint(0, .48, .04, nose - neck, grazing ? 0 : 14 * sin(t * .6));
  box(0, .02, .04, .24, .22, .26, coat);   // skull
  box(0, -.02, .22, .16, .15, .18, coat);  // muzzle
  box(0, -.01, .315, .12, .08, .03, dark); // nose
  box(0, -.08, .2, .12, .04, .14, pale);   // jaw
  for (int side : {-1, 1}) {
    bool blink = nowAndThen(t, 1.1) > .5;
    box(side * .121, .05, .06, .01, blink ? .01 : .05, .05, dark); // eye
    // Ears stick out sideways and flick now and then.
    double flick = 30 * nowAndThen(t + side, 1.6);
    glPushMatrix();
    joint(side * .1, .1, -.04, -10, 0, side * (-55 - flick));
    box(0, .1, 0, .06, .2, .1, coat, pale);
    glPopMatrix();
  }
  if (stag) // antlers: a beam each side with three tines
    for (int side : {-1, 1}) {
      glPushMatrix();
      joint(side * .07, .12, -.02, -15, 0, side * -25);
      box(0, .2, 0, .04, .4, .04, 0xd8c39a);
      for (int i = 0; i < 3; i++) {
        glPushMatrix();
        joint(0, .12 + i * .11, 0, 45 - i * 10, 0, side * 25);
        box(0, .07, 0, .03, .14, .03, 0xe6d4ad);
        glPopMatrix();
      }
      glPopMatrix();
    }
  glPopMatrix();
}

// --- Rabbit -----------------------------------------------------------------

void rabbit(const Animal &a, double t) {
  int coat = a.id[2] == 4 ? 0x8a7560 : 0xa69279, pale = 0xece3d4,
      dark = 0x1d1716;
  bool moving = a.speed > 0 && !a.dead;
  t += a.id[2] * 2.1;
  // A hop is a quick arc: up and forward, the body tipping as it goes.
  double hop = moving ? abs(sin(t * (a.speed > 4 ? 8 : 5.5))) : 0;
  glTranslated(0, .2 * hop, 0);
  glRotated(-12 * hop, 1, 0, 0);

  box(0, .15, -.03, .22, .22, .3, coat, pale); // body
  box(0, .14, -.13, .26, .2, .16, coat);       // haunches
  box(0, .18, -.22, .08, .08, .06, pale);      // tail
  for (int side : {-1, 1}) {
    // Hind feet: tucked under when sitting, kicked back mid-hop.
    glPushMatrix();
    joint(side * .1, .07, -.1, 70 * hop);
    box(0, -.05, .04, .06, .04, .18, coat, pale);
    glPopMatrix();
    box(side * .06, .05, .1, .05, .1, .05, coat); // front paws
  }
  // Head, with ears up (one flops now and then) and a twitching nose.
  glPushMatrix();
  joint(0, .28, .12, moving ? -10 : 6 * sin(t * .7));
  box(0, 0, .03, .16, .15, .17, coat);
  box(0, -.02 + .004 * sin(t * 20), .125, .04, .03, .02, 0xc98e8e);
  for (int side : {-1, 1}) {
    box(side * .081, .03, .05, .01, .04, .04, dark); // eye
    double flop = side > 0 ? 50 * nowAndThen(t, .4) : 0;
    glPushMatrix();
    joint(side * .04, .07, -.02, 15 + flop, 0, side * -8);
    box(0, .1, 0, .055, .2, .03, coat, pale);
    glPopMatrix();
  }
  glPopMatrix();
}

// --- Bird -------------------------------------------------------------------

void bird(const Animal &a, double t) {
  int body = 0x2e3236, wing = 0x3c4248, beak = 0xd8a640;
  bool perched = a.activity == Activity::Perched || a.dead;
  t += a.id[2] * .7;
  if (perched && !a.dead) {
    // Hop and peck: the body tips forward now and then.
    glTranslated(0, .03 * nowAndThen(t, 3), 0);
    glRotated(30 * nowAndThen(t, 2.3), 1, 0, 0);
  }
  glTranslated(0, perched ? .13 : 0, 0);
  box(0, 0, 0, .12, .12, .26, body, 0x5a5e62);
  box(0, .06, .15, .1, .1, .1, body); // head
  box(0, .05, .23, .03, .03, .07, beak);
  for (int side : {-1, 1})
    box(side * .051, .08, .17, .01, .025, .025, 0xe8e8e8); // eyes
  glPushMatrix();                                          // tail
  joint(0, .02, -.13, -10);
  box(0, 0, -.07, .1, .02, .14, wing);
  glPopMatrix();
  if (perched) {
    for (int side : {-1, 1}) {
      box(side * .065, .01, -.02, .02, .08, .2, wing);   // folded wings
      box(side * .03, -.09, .02, .015, .07, .015, beak); // legs
    }
    return;
  }
  // Flying: flap in bursts, glide in between with wings held out.
  bool flapping = sin(t * .8) > -.2;
  double beat = flapping ? 40 * sin(t * 10) : 5;
  for (int side : {-1, 1}) {
    glPushMatrix();
    joint(side * .06, .03, .02, 0, 0, side * beat);
    box(side * .17, 0, 0, .34, .02, .16, wing);
    joint(side * .34, 0, 0, 0, 0, side * beat * .5); // the tip bends more
    box(side * .1, 0, -.02, .2, .015, .12, wing);
    glPopMatrix();
  }
}
} // namespace

void wildlife(Game &g, const Player &p, double clock) {
  furTexture();
  for (auto &a : g.w.wildlife(p.x, p.z, int(clock))) {
    glPushMatrix();
    glTranslated(a.feet[0], a.feet[1], a.feet[2]);
    glRotated(a.heading * 57.29578, 0, 1, 0);
    double t = clock / 60.; // seconds
    Species kind = a.species();
    if (a.dead) { // lying on its side
      double hip = kind == Species::Deer     ? .95
                   : kind == Species::Rabbit ? .15
                                             : .06;
      glTranslated(0, .2 * hip + .05, 0);
      glRotated(90, 0, 0, 1);
      glTranslated(0, -hip, 0);
    }
    if (kind == Species::Bird)
      bird(a, t);
    else if (kind == Species::Rabbit)
      rabbit(a, t);
    else {
      double s = a.young() ? .6 : a.id[2] == 0 ? 1.05 : .9;
      glScaled(s, s, s);
      deer(a, t);
    }
    glPopMatrix();
  }
  glDisable(GL_TEXTURE_2D);
}
