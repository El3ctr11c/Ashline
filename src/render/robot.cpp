// ===========================================================================
//  robot.cpp  —  the players' robots
// ===========================================================================
//  Every player is a colony robot: lean armoured plates over a dark frame,
//  with glowing optics, a glowing core in the chest and a choice of head,
//  frame and back (avatar.hpp). The robot is built from boxes with part()
//  (gfx.cpp), like the animals, in a local space where y is up from the
//  feet and the robot faces -z.
#include "render/render_parts.hpp"
#include <cmath>
using namespace std;

namespace {
// Colour c scaled by f (for pulsing glows and darker joints).
int scaled(int c, double f) {
  auto channel = [&](int shift) {
    return min(255, int(((c >> shift) & 255) * f)) << shift;
  };
  return channel(16) | channel(8) | channel(0);
}

// The head, drawn from the neck up, facing -z.
void head(const Avatar &look, int glow) {
  int plate = look.plating(), trim = look.trim(), dark = 0x0b0d10;
  for (int side : {-1, 1}) // audio pickups on both sides
    part(side * .165, .07, .02, .04, .13, .15, trim);
  switch (look.pick[Avatar::Head]) {
  case 0: // VISOR: one slit of light across a smooth helmet
    part(0, 0, 0, .3, .27, .32, plate);
    part(0, .095, -.15, .27, .075, .04, dark);
    part(0, .113, -.171, .23, .035, .01, glow);
    part(0, 0, -.13, .2, .07, .08, trim); // jaw
    break;
  case 1: // TWIN OPTICS: two eyes in a dark faceplate
    part(0, 0, 0, .3, .26, .3, plate);
    part(0, .045, -.15, .24, .15, .02, dark);
    for (int side : {-1, 1})
      part(side * .065, .12, -.163, .065, .05, .01, glow);
    for (int i = -1; i <= 1; i++) // mouth vents
      part(i * .045, .06, -.163, .025, .03, .01, trim);
    break;
  case 2: // CYCLOPS: one big lens in a ring
    part(0, 0, 0, .32, .28, .32, plate);
    part(0, .065, -.165, .16, .15, .02, trim);
    part(0, .08, -.176, .12, .12, .01, dark);
    part(0, .1, -.183, .07, .08, .01, glow);
    break;
  default: // GRILLE: tall head, glowing slots and a crest
    part(0, 0, 0, .28, .3, .3, plate);
    part(0, .05, -.15, .22, .19, .02, dark);
    for (int i = -2; i <= 2; i++)
      part(i * .04, .07, -.162, .018, .15, .01, glow);
    part(0, .3, .02, .04, .08, .26, trim);
  }
}

// What the robot carries on its back.
void back(const Avatar &look, int glow, int clock) {
  int plate = look.plating(), trim = look.trim();
  switch (look.pick[Avatar::Back]) {
  case 0: // EXHAUST: two stacks, glowing at the top
    for (int side : {-1, 1}) {
      part(side * .1, 1.0, .2, .08, .4, .08, trim);
      part(side * .1, 1.4, .2, .06, .02, .06, glow);
    }
    break;
  case 1: // ANTENNA: a radio pack with a blinking tip
    part(0, .98, .2, .3, .32, .1, trim);
    part(.12, 1.3, .22, .02, .45, .02, trim);
    part(.12, 1.75, .22, .045, .045, .045,
         clock % 90 < 45 ? glow : scaled(glow, .35));
    break;
  case 2: // FINS: two swept blades with lit edges
    for (int side : {-1, 1}) {
      glPushMatrix();
      glTranslated(side * .12, 1.02, .2);
      glRotated(side * 22, 0, 0, 1);
      glRotated(-15, 1, 0, 0);
      part(0, 0, .06, .03, .52, .2, plate);
      part(0, .5, .06, .035, .03, .2, glow);
      glPopMatrix();
    }
    break;
  default: // NONE
    break;
  }
}
} // namespace

void robot(const Avatar &look, const RobotPose &pose) {
  int plate = look.plating(), trim = look.trim();
  // The core and optics breathe slowly.
  int glow = scaled(look.glow(), .85 + .15 * sin(pose.clock * .05));
  int frame = look.pick[Avatar::Frame];
  // Scout is lean, Brute is broad in the chest and shoulders.
  double wide = frame == 1   ? .86
                : frame == 2 ? 1.18
                             : 1,
         pad = frame == 1   ? .15
               : frame == 2 ? .29
                            : .21;
  double breath = pose.breath;

  // Legs swing from the hips.
  for (int side : {-1, 1}) {
    glPushMatrix();
    glTranslated(side * .13, .8, 0);
    glRotated(side * pose.stride, 1, 0, 0);
    part(0, -.42, 0, .13, .42, .15, trim);                // thigh
    part(0, -.38, -.03, .17 * wide, .3, .13, plate);      // thigh plate
    part(0, -.52, -.08, .12, .12, .08, plate);            // knee cap
    part(0, -.78, 0, .11, .36, .13, trim);                // shin
    part(0, -.74, -.05, .15, .28, .08, plate);            // shin guard
    part(0, -.8, -.05, .17, .07, .32, scaled(plate, .7)); // foot
    glPopMatrix();
  }
  // Hips, waist and chest.
  part(0, .7, 0, .36 * wide, .17, .24, trim);
  part(0, .86, 0, .16, .13, .14, trim);
  part(0, .97, 0, .42 * wide, .2 + breath, .27, plate);
  part(0, 1.15 + breath, 0, .52 * wide, .24, .32, plate);
  part(0, 1.38 + breath, 0, .3, .05, .24, trim);   // collar
  part(0, 1.1 + breath, -.162, .1, .1, .02, glow); // the core
  for (int side : {-1, 1})
    part(side * .16 * wide, 1.04 + breath, -.14, .08, .02, .02, trim);
  back(look, glow, pose.clock);

  // Arms hang from the shoulders under armoured pads.
  for (int side : {-1, 1}) {
    int i = side > 0;
    double x = side * (.3 * wide + .03);
    part(x, 1.28 + breath, 0, pad, .17, .27, plate);
    part(x, 1.45 + breath, 0, pad * .7, .025, .2, trim);
    glPushMatrix();
    glTranslated(x, 1.32 + breath, 0);
    if (i)
      glRotated(pose.rightRoll, 0, 0, 1);
    glRotated(pose.shoulder[i], 1, 0, 0);
    part(0, -.3, 0, .1, .3, .12, trim);     // upper arm
    part(0, -.2, .05, .03, .18, .03, glow); // a lit hydraulic line
    part(0, -.34, 0, .13, .08, .13, plate); // elbow
    glTranslated(0, -.28, 0);
    glRotated(pose.elbow[i], 1, 0, 0);
    part(0, -.27, 0, .14 * wide, .27, .16, plate); // forearm
    part(0, -.31, 0, .12, .05, .14, trim);         // wrist
    glTranslated(0, -.34, 0);
    part(0, -.09, 0, .12, .12, .14, trim);    // hand
    part(0, -.15, -.03, .11, .07, .05, trim); // fingers
    if (i && pose.hand)
      pose.hand();
    glPopMatrix();
  }
  // The neck, then the head tilts with where the robot is looking.
  part(0, 1.4 + breath, 0, .1, .08, .1, trim);
  glPushMatrix();
  glTranslated(0, 1.45 + breath, 0);
  glRotated(pose.headPitch, 1, 0, 0);
  head(look, glow);
  glPopMatrix();
}

void robotPreview(const Avatar &look, float cx, float cy, float size,
                  int clock) {
  // The HUD uses a flat projection with y pointing down, so flip y, and
  // squash depth to fit the projection's -1..1 range while still sorting
  // the robot's own parts front to back.
  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glPushMatrix();
  glTranslated(cx, cy, 0);
  glScaled(size, -size, size * .0005);
  glRotated(12, 1, 0, 0);               // look slightly down on it
  glRotated(180 + clock * .6, 0, 1, 0); // turn slowly, starting face on
  glTranslated(0, -.9, 0);              // centre on the waist
  RobotPose pose;
  pose.clock = clock;
  pose.breath = .008 * sin(clock * .055);
  pose.shoulder[0] = pose.shoulder[1] = 4 * sin(clock * .03);
  robot(look, pose);
  glPopMatrix();
  glDisable(GL_DEPTH_TEST);
}
