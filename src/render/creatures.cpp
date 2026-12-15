// ===========================================================================
//  creatures.cpp  —  drawing deer, cows, pigs, sheep, rabbits, squirrels
//                    and birds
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
#include "sim/game.hpp"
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

// 0 to 1: how red the animal being drawn flashes from a fresh hit.
static double hurtFlash = 0;
void tint(int c, double shade) {
  double r = (c >> 16 & 255) * shade / 255, g = (c >> 8 & 255) * shade / 255,
         b = (c & 255) * shade / 255;
  glColor3d(r + (1 - r) * hurtFlash * .8, g * (1 - .6 * hurtFlash),
            b * (1 - .6 * hurtFlash));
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
// --- Farm animals: cow, pig, sheep -------------------------------------------
// These three share a body plan: a box of a body on four legs, a head on
// the front that dips to graze, and a tail. legs() draws the legs; each
// animal draws its own body, head and tail.

// Four legs hanging from hips `hipY` high, `wide` apart side to side and
// `long_` apart front to back, each `length` long. Walking, diagonal pairs
// swing together; running, front then back pair.
void legs(const Animal &a, double t, double hipY, double wide, double long_,
          double length, double thick, int coat, int hoof) {
  double speed = a.dead ? 0 : a.speed;
  double phase = t * (2.8 + 1.4 * speed), swing = min(30., 10 * speed);
  bool running = a.activity == Activity::Fleeing;
  for (int side : {-1, 1})
    for (int end : {-1, 1}) {
      bool first = running ? end > 0 : side * end > 0;
      glPushMatrix();
      joint(side * wide / 2, hipY, end * long_ / 2,
            swing * sin(phase + (first ? 0 : M_PI)));
      box(0, -length / 2, 0, thick, length, thick, coat);
      box(0, -length + .03, .01, thick * 1.1, .06, thick * 1.2, hoof);
      glPopMatrix();
    }
}

// How far the head dips: down to the grass while grazing, looking up now
// and then; level while walking; up when fleeing. Degrees, nose down.
double headDip(const Animal &a, double t) {
  if (a.dead)
    return 10;
  if (a.activity == Activity::Grazing)
    return 55 - 45 * nowAndThen(t, .35) + 3 * sin(t * 6);
  return a.activity == Activity::Fleeing ? -10 : 8;
}

void cow(const Animal &a, double t) {
  t += a.id[2] * 1.7;
  bool bull = a.id[2] == 0;
  // Each herd is black-and-white or brown, picked from its region.
  bool patched = (a.id[0] * 31 + a.id[1] * 17) & 1;
  int coat = patched ? 0xe8e4dc
             : bull  ? 0x5c3720
                     : 0x7d4a2b,
      patch = 0x23201f, pale = 0xeee6d8, pink = 0xd9a093, hoof = 0x2a2420;
  double bob = a.dead ? 0 : .02 * sin(t * 5 * a.speed);
  glTranslated(0, bob, 0);
  box(0, .98, 0, .66, .66, 1.3, coat, pale); // body
  if (patched)                               // black patches on the hide
    for (int i = 0; i < 4; i++)
      box((i % 2 ? .312 : -.312), 1.0 + .1 * (i % 3), -.4 + i * .27, .01, .26,
          .3, patch);
  if (!bull)
    box(0, .63, -.28, .24, .1, .26, pink); // udder
  legs(a, t, .68, .44, .92, .68, .16, coat, hoof);
  // Tail: hangs from the rump, swishes, with a dark tuft.
  glPushMatrix();
  joint(0, 1.24, -.66, 175, 25 * sin(t * 1.3));
  box(0, .3, 0, .05, .6, .05, coat);
  box(0, .64, 0, .09, .14, .09, patch);
  glPopMatrix();
  // Head: a long skull with a broad pale muzzle, ears out and short horns.
  glPushMatrix();
  joint(0, 1.12, .66, headDip(a, t), 10 * sin(t * .5));
  box(0, 0, .2, .34, .36, .4, coat);
  box(0, -.08, .43, .3, .22, .14, pink); // muzzle
  for (int side : {-1, 1}) {
    box(side * .06, -.07, .505, .06, .05, .01, 0x3a2622); // nostrils
    box(side * .171, .06, .3, .01, .05, .06, 0x161212);   // eyes
    glPushMatrix();
    joint(side * .19, .11, .12, 0, 0, side * (-80 - 20 * nowAndThen(t, 1.4)));
    box(0, .1, 0, .08, .2, .1, coat, pink); // ears
    glPopMatrix();
    glPushMatrix();
    joint(side * .14, .18, .1, 0, 0, side * -60);
    box(0, .07, 0, .05, bull ? .22 : .12, .05, 0xe0d3b0); // horns
    glPopMatrix();
  }
  glPopMatrix();
}

void pig(const Animal &a, double t) {
  t += a.id[2] * 2.3;
  bool boar = a.id[2] == 0;
  // Pink farm pigs, or brown, bristly hogs.
  bool wild = (a.id[0] * 13 + a.id[1] * 7) % 3 == 0;
  int coat = wild ? (boar ? 0x4a372c : 0x66503f) : (boar ? 0xd88f86 : 0xe6a59c),
      snout = wild ? 0x7b6152 : 0xf1b7ae, hoof = 0x3a2c28;
  box(0, .45, 0, .44, .4, .82, coat); // body
  box(0, .5, .32, .46, .44, .22, coat);
  if (wild) // a bristly ridge along the back
    box(0, .67, .05, .08, .04, .7, 0x2c221c);
  legs(a, t, .3, .28, .56, .3, .1, coat, hoof);
  // A curly tail: three little boxes, each turned from the last.
  glPushMatrix();
  joint(0, .58, -.41, -40 + 20 * sin(t * 4));
  for (int i = 0; i < 3; i++) {
    box(0, 0, -.03, .04, .04, .06, coat);
    joint(0, 0, -.05, -70);
  }
  glPopMatrix();
  // Head with a flat snout; rooting at the ground while grazing.
  glPushMatrix();
  joint(0, .52, .44, headDip(a, t) * .7 + 8 * nowAndThen(t, 2));
  box(0, 0, .12, .32, .3, .26, coat);
  box(0, -.04, .29, .17, .13, .08, snout);
  for (int side : {-1, 1}) {
    box(side * .04, -.04, .334, .03, .04, .01, 0x5c3b36); // nostrils
    box(side * .161, .05, .17, .01, .04, .04, 0x161212);  // eyes
    glPushMatrix();                                       // floppy ears
    joint(side * .11, .14, .08, 35 + 10 * nowAndThen(t + side, 1.2), 0,
          side * -20);
    box(0, .02, .07, .1, .03, .14, coat);
    glPopMatrix();
    if (boar) // tusks
      box(side * .07, -.1, .33, .025, .06, .025, 0xece3cc);
  }
  glPopMatrix();
}

void sheep(const Animal &a, double t) {
  t += a.id[2] * 1.3;
  bool ram = a.id[2] == 0, black = a.id[2] == 2 && (a.id[0] + a.id[1]) % 2;
  int wool = black ? 0x3b3633 : 0xe7e1d1, face = 0x2b2725, leg = 0x2f2a27,
      hoof = 0x1d1a18;
  // A woolly body: a big box with a few lumps so it looks fluffy.
  box(0, .72, 0, .56, .48, .82, wool);
  for (int i = 0; i < 6; i++)
    box((i % 3 - 1) * .2, .96 + .02 * (i % 2), -.3 + i * .12, .2, .08, .18,
        wool);
  legs(a, t, .5, .32, .58, .5, .08, leg, hoof);
  box(0, .82, -.44, .14, .14, .08, wool); // stubby tail
  glPushMatrix();
  joint(0, .86, .42, headDip(a, t));
  box(0, .04, .1, .26, .22, .22, wool); // wool cap
  box(0, -.02, .2, .18, .2, .26, face); // long dark face
  for (int side : {-1, 1}) {
    box(side * .091, .03, .24, .01, .03, .04, 0xd8c38a); // eyes
    glPushMatrix();
    joint(side * .12, .02, .14, 0, 0, side * -95);
    box(0, .08, 0, .05, .16, .08, face); // ears stick out sideways
    glPopMatrix();
    if (ram) { // horns curling round beside the face
      glPushMatrix();
      joint(side * .12, .1, .08, 0, side * 20, 0);
      for (int i = 0; i < 4; i++) {
        box(side * .03, 0, 0, .07, .07, .07, 0xc8b590);
        joint(side * .03, -.03, .04, 50);
      }
      glPopMatrix();
    }
  }
  glPopMatrix();
}

// --- Squirrel ---------------------------------------------------------------

void squirrel(const Animal &a, double t) {
  int coat = a.id[2] == 11 ? 0x9b5530 : 0x8a6a55, pale = 0xe8d9c2,
      dark = 0x1b1514;
  bool moving = a.speed > 0 && !a.dead;
  t += a.id[2] * 1.9;
  double hop = moving ? abs(sin(t * 9)) : 0;
  // Sitting up to nibble, now and then: the body tips back.
  double sit = moving || a.dead ? 0 : 1 - nowAndThen(t, .5);
  glTranslated(0, .1 * hop, 0);
  glRotated(-45 * sit - 10 * hop, 1, 0, 0);
  box(0, .1, 0, .1, .1, .2, coat, pale); // body
  for (int side : {-1, 1}) {
    box(side * .05, .03, -.05, .04, .06, .08, coat);              // haunches
    box(side * .03, .05 + .03 * sit, .09, .025, .05, .025, coat); // paws
  }
  // The bushy tail curls up over the back, swishing.
  glPushMatrix();
  joint(0, .11, -.09, 120 + 15 * sin(t * 3));
  box(0, 0, -.06, .09, .09, .12, coat);
  joint(0, 0, -.11, -40);
  box(0, 0, -.06, .11, .11, .13, coat);
  joint(0, 0, -.11, -40);
  box(0, 0, -.04, .09, .09, .1, coat);
  glPopMatrix();
  glPushMatrix();
  joint(0, .14, .1, -10 * sit);
  box(0, .02, .04, .09, .08, .09, coat);
  box(0, .0, .09, .04, .04, .02, pale);
  for (int side : {-1, 1}) {
    box(side * .046, .04, .06, .005, .02, .02, dark);
    box(side * .03, .08, .02, .025, .05, .02, coat); // ears
  }
  glPopMatrix();
}
// Street warden. Split ceramic shell, articulated legs and a central optic.
void drawWalker(const Cell &home, const Walker &r) {
  constexpr int steel = 0x404e5b, dark = 0x111923, shell = 0x536374,
                copper = 0x985539;
  glPushMatrix();
  glTranslated(r.x, home[1], r.z);
  glRotated(r.heading * 180 / M_PI, 0, 1, 0);
  if (!r.hp) {
    box(0, .15, 0, .87, .28, .65, dark);
    box(0, .31, 0, .56, .12, .49, steel);
    box(0, .39, 0, .32, .06, .23, 0x55ffca);
    for (int s : {-1, 1}) {
      glPushMatrix();
      joint(.43 * s, .22, .07, 12, 25 * s, 38 * s);
      box(0, 0, 0, .24, .44, .55, copper);
      box(0, -.1, .28, .2, .18, .2, steel);
      glPopMatrix();
    }
    glPopMatrix();
    return;
  }
  hurtFlash = r.flash / 12.;
  // Solve the thigh and shin angles from the foot position. The planted
  // foot stays level while the opposite foot clears the street.
  double bob = r.moving ? .035 * cos(2 * r.stride) : 0;
  double hip = .91 + Walker::Lift + bob;
  for (int s : {-1, 1}) {
    double reach = r.moving ? s * .47 * sin(r.stride) : 0;
    double lift = r.moving ? .22 * max(0., s * cos(r.stride)) : 0;
    double drop = hip - .10 - lift;
    double bend = acos(clamp(hypot(drop, reach) / 1.90, 0., 1.));
    double thigh = -atan2(reach, drop) - bend;
    glPushMatrix();
    joint(s * .265, hip, 0, thigh * 180 / M_PI);
    box(0, -.45, 0, .16, .91, .18, dark);
    box(0, -.28, 0, .22, .51, .26, steel);
    box(s * .11, -.33, 0, .065, .57, .19, shell);
    box(0, -.67, .09, .085, .36, .05, 0x8a9698);
    joint(0, -.95, 0, 2 * bend * 180 / M_PI);
    box(0, 0, 0, .29, .25, .28, steel);
    box(0, 0, .15, .21, .09, .05, copper);
    box(0, -.48, 0, .14, .92, .16, dark);
    box(0, -.37, .02, .185, .54, .21, shell);
    box(0, -.65, 0, .18, .075, .19, copper);
    box(0, -.84, 0, .23, .19, .22, steel);
    joint(0, -.95, 0, -(thigh + 2 * bend) * 180 / M_PI);
    box(0, 0, .055, .34, .19, .52, dark);
    box(0, .055, .17, .35, .1, .28, steel);
    glPopMatrix();
  }
  glTranslated(0, Walker::Lift + bob, 0);
  box(0, .94, 0, .72, .25, .4, dark);
  box(0, 1.32, 0, .82, .64, .65, steel);
  box(0, 1.69, -.035, .79, .15, .67, shell);
  box(0, 1.43, .33, .77, .34, .13, dark);
  int light = r.alert ? (r.lock > 68 ? 0xffdd93 : 0xff3924) : 0x59fff1;
  box(0, 1.43, .407, .54, .07, .03, light);
  box(0, 1.43, .43, .17, .18, .06, light);
  box(0, 1.43, .47, .08, .08, .03, 0xfff9cd);
  for (int s : {-1, 1}) {
    if (r.kind == Walker::Brute) {
      box(s * .52, 1.47, 0, .33, .62, .75, dark);
      box(s * .52, 1.61, .39, .28, .12, .06, 0xdb8c35);
      box(s * .52, 1.44, .39, .28, .055, .06, 0xdb8c35);
    } else if (r.kind == Walker::Arc) {
      box(s * .52, 1.7, -.22, .12, .58, .13, steel);
      box(s * .52, 1.94, -.22, .14, .12, .14, 0xbb8cff);
      box(s * .51, 1.52, .37, .15, .29, .07, 0xbb8cff);
    }
    box(s * .455, 1.43, -.04, .18, .55, .62, steel);
    box(s * .5, 1.65, 0, .17, .2, .67, shell);
    box(s * .56, 1.14, .035, .19, .3, .48, dark);
    box(s * .56, 1.14, .29, .13, .15, .06, light);
    for (int i = 0; i < 3; i++)
      box(.16 * s, 1.08 + i * .055, .34, .23, .028, .045, dark);
  }
  box(-.29, 1.86, -.22, .045, .25, .045, dark);
  box(-.29, 1.99, -.22, .08, .07, .08, light);
  glPopMatrix();
  hurtFlash = 0;
  if (r.beam) {
    glDisable(GL_TEXTURE_2D);
    glColor3f(1, .26, .12);
    glBegin(GL_LINES);
    for (double offset : {-.012, 0., .012}) {
      glVertex3d(r.x, home[1] + Walker::Eye + bob + offset, r.z);
      glVertex3dv(r.endpoint.data());
    }
    glEnd();
    glEnable(GL_TEXTURE_2D);
  }
}
} // namespace

void wildlife(Game &g, const Player &p, double clock) {
  furTexture();
  for (auto &[home, r] : g.w.walkers)
    if (!r.salvaged && hypot(r.x - p.x, r.z - p.z) < 74)
      drawWalker(home, r);
  for (auto &a : g.w.wildlife(p.x, p.z, int(clock))) {
    glPushMatrix();
    glTranslated(a.feet[0], a.feet[1], a.feet[2]);
    glRotated(a.heading * 57.29578, 0, 1, 0);
    double t = clock / 60.; // seconds
    Species kind = a.species();
    // Flash red for a third of a second after each hit.
    auto wound = g.w.wounds.find(a.id);
    hurtFlash = wound == g.w.wounds.end()
                    ? 0
                    : max(0., 1 - age(int(clock), wound->second.since) / 20.);
    if (a.dead) { // lying on its side
      double hip = kind == Species::Deer    ? .95
                   : kind == Species::Cow   ? .95
                   : kind == Species::Sheep ? .7
                   : kind == Species::Pig   ? .45
                   : a.small()              ? .13
                                            : .06;
      glTranslated(0, .2 * hip + .05, 0);
      glRotated(90, 0, 0, 1);
      glTranslated(0, -hip, 0);
    }
    // The young of a herd are smaller copies.
    double young = a.young() ? .6 : 1;
    if (kind == Species::Bird)
      bird(a, t);
    else if (kind == Species::Rabbit)
      rabbit(a, t);
    else if (kind == Species::Squirrel)
      squirrel(a, t);
    else if (kind != Species::Deer) {
      glScaled(young, young, young);
      if (kind == Species::Cow)
        cow(a, t);
      else if (kind == Species::Pig)
        pig(a, t);
      else
        sheep(a, t);
    } else {
      double s = a.young() ? .6 : a.id[2] == 0 ? 1.05 : .9;
      glScaled(s, s, s);
      deer(a, t);
    }
    glPopMatrix();
  }
  hurtFlash = 0;
  glDisable(GL_TEXTURE_2D);
}
