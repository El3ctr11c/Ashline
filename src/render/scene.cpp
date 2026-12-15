// ===========================================================================
//  scene.cpp  —  3D objects that are not part of a chunk mesh
// ===========================================================================
//  These change every frame (airships move, machines animate, rain falls),
//  so they are drawn directly instead of being baked into display lists.
#include "render/render_parts.hpp"
#include "sim/airship.hpp"
#include "sim/tank.hpp"
using namespace std;

// --- Airships
// ----------------------------------------------------------------- Drawn in
// ship-local coordinates (airship.hpp): x to starboard, y up, and the bow
// toward -z. part() boxes are centred on x and z, and stand on y.
using namespace Deck;

// The balloon: a riveted envelope, built along +x and turned to face the bow.
static void balloon(double wear) {
  glPushMatrix();
  glRotated(90, 0, 1, 0);
  glBegin(GL_QUADS);
  for (int i = 0; i < 44; i++)
    for (int j = 0; j < 24; j++) {
      double shade = (.78 + .25 * sin((j + .5) * .261799) + .06 * (j % 2)) *
                     (.55 + .45 * wear);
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
  for (int i = 0; i < 4; i++) { // tail fins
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
  glPopMatrix();
}

// The helm: a pedestal, a gauge board in front of the pilot, the ship's
// wheel and the throttle lever.
static void helmConsole(const Airship &s) {
  const int iron = 0x3b3530, brass = 0xc49a4a;
  double z = console.cz();
  part(0, Floor, z, 1.5, .9, 1.2, iron);
  part(0, Floor + .9, z, 1.56, .06, 1.26, 0x4d4236);
  part(0, Floor + .9, console.z1 + .02, 1.56, .07, .06, brass);
  // The gauge board stands at the front of the pedestal, leaning back,
  // with its dials facing the pilot (+z).
  glPushMatrix();
  glTranslated(0, Floor + .94, console.z0 + .2);
  glRotated(-24, 1, 0, 0);
  part(0, 0, 0, 1.4, .52, .06, 0x23282a);
  part(0, .52, 0, 1.46, .05, .1, brass);
  double charge = s.power / capacity(s), wear = s.hull / MaxHull;
  auto bar = [](double x, double y, double fill, int lit, int dark) {
    for (int i = 0; i < 8; i++)
      part(x - .25 + (i + .5) * .0625, y, .04, .05, .1, .02,
           (i + .5) / 8 <= fill ? lit : dark);
  };
  bar(-.4, .3, charge, 0x52f2dc, 0x23433f);                      // power
  bar(.4, .3, wear, wear > .35 ? 0x8ee05a : 0xff5a3c, 0x3d2a26); // hull
  part(-.4, .12, .04, .22, .06, .02, 0x52f2dc); // labels: a colour each
  part(.4, .12, .04, .22, .06, .02, 0x8ee05a);
  // A compass in the middle whose needle swings with the heading.
  part(0, .1, .04, .32, .32, .02, 0xe8dcc0);
  glPushMatrix();
  glTranslated(0, .26, .06);
  glRotated(-s.yaw * 57.29578, 0, 0, 1);
  part(0, 0, 0, .025, .13, .02, 0xd23b2b);
  glPopMatrix();
  // Fuel lamp: lit while the generator has something to burn.
  part(-.62, .38, .04, .07, .07, .03, s.fuel ? 0xffa53a : 0x4a3a2a);
  glPopMatrix();
  // The wheel, turning with the rudder.
  glPushMatrix();
  glTranslated(0, Floor + .98, console.z1 + .12);
  glRotated(-s.rudder * 120, 0, 0, 1);
  part(0, -.04, 0, .09, .08, .14, brass); // hub
  for (int k = 0; k < 16; k++) {
    glPushMatrix();
    glRotated(k * 22.5, 0, 0, 1);
    if (k % 2 == 0) {
      part(0, 0, 0, .022, .29, .022, 0x6b4a2c); // spoke
      part(0, .29, 0, .04, .07, .04, 0x8a6238); // handle
    }
    part(0, .2, 0, .085, .045, .05, 0xa0784a); // a piece of the rim
    glPopMatrix();
  }
  glPopMatrix();
  // Throttle lever on the right, tipping forward with the throttle.
  glPushMatrix();
  glTranslated(.55, Floor + .94, console.z1 - .25);
  glRotated(-s.throttle * 35, 1, 0, 0);
  part(0, 0, 0, .04, .34, .04, 0x2a2a2a);
  part(0, .34, 0, .09, .09, .09, 0xd8432f);
  glPopMatrix();
}

// A swivel cannon on the rail, aimed by its gunner (or resting outboard).
static void deckCannon(int station, double yaw, double pitch, bool flash) {
  Point at = cannonPivot(station);
  part(at[0], Floor, at[2], .5, .75, .5, 0x3a3f42);
  part(at[0], Floor + .75, at[2], .34, .3, .34, 0x555b5e);
  glPushMatrix();
  glTranslated(at[0], at[1], at[2]);
  glRotated(-yaw * 57.29578, 0, 1, 0);        // barrel along -z, as yaw 0 looks
  part(-.2, -.25, 0, .06, .35, .3, 0x2c3133); // yoke
  part(.2, -.25, 0, .06, .35, .3, 0x2c3133);
  glRotated(pitch * 57.29578, 1, 0, 0);
  part(0, -.14, -.45, .28, .28, 1.5, 0x2b2f31);  // barrel
  part(0, -.17, -1.15, .34, .34, .14, 0x8d7240); // muzzle ring
  part(0, -.16, .32, .32, .32, .22, 0x8d7240);   // breech
  part(0, -.07, .5, .1, .1, .16, 0x2b2f31);      // handle
  if (flash)
    part(0, -.28, -1.45, .56, .56, .5, 0xffd27a);
  glPopMatrix();
}

// The engine room at the stern: generator, battery bank, repair locker.
static void engineRoom(const Airship &s, int tick) {
  part(generator.cx(), Floor, generator.cz(), 1.5, 1.1, 1.55, 0x4a4038);
  part(generator.cx(), Floor + 1.1, generator.cz(), 1.56, .06, 1.6, 0x7b6a52);
  bool burning = s.fuel > 0;
  double flicker = burning ? .8 + .2 * sin(tick * .7) : 1;
  color(burning ? 0xff8c2e : 0x2a2420, flicker);
  part(generator.x1 + .02, Floor + .3, generator.cz(), .04, .4, .55,
       burning ? 0xff8c2e : 0x2a2420);                   // the firebox door
  part(-1.9, Floor + 1.1, 6.4, .26, 2.2, .26, 0x3a3532); // chimney
  for (int c = 0; c <= s.cells; c++) { // the bank: built-in cell, then fitted
    double z = batteries.z0 + .2 + c * .37;
    part(batteries.cx(), Floor, z, 1.4, .8, .3, 0x2d3a3d);
    double fill = s.power / capacity(s);
    part(batteries.cx(), Floor + .8, z, 1.1, .05, .12,
         fill > (c + .5) / (s.cells + 1) ? 0x52f2dc : 0x23433f);
  }
  part(locker.cx(), Floor, locker.cz(), 1, .7, .6, 0xa23a2a); // repairs
  part(locker.cx(), Floor + .7, locker.cz(), .7, .1, .12, 0x2a2a2a);
}

static void deckAndCabin(const Airship &s) {
  const int post = 0x5a4630, trim = 0x3a3f42;
  // Planks, with a keel and a pointed bow under them.
  for (int i = 0; i < 10; i++)
    part(-2.25 + i * .5, Floor - .2, 0, .48, .2, 2 * HalfLength,
         i % 2 ? 0x8a6a45 : 0x7d5f3d);
  part(0, Floor - .65, 0, 4.4, .45, 2 * HalfLength - .4, 0x473d34);
  part(0, Floor - .55, -HalfLength - .4, 2.4, .5, .8, 0x473d34);
  // Rails down both sides and across the stern.
  for (double side : {-1., 1.}) {
    double x = side * (HalfBeam - .08);
    for (double z = CabinBack; z <= HalfLength; z += 1.35)
      part(x, Floor, z, .1, 1.05, .1, post);
    part(x, Floor + 1, (CabinBack + HalfLength) / 2, .12, .08,
         HalfLength - CabinBack, 0x6b5238);
    part(x, Floor + .5, (CabinBack + HalfLength) / 2, .06, .05,
         HalfLength - CabinBack, 0x6b5238);
  }
  part(0, Floor + 1, HalfLength - .08, 2 * HalfBeam, .08, .12, 0x6b5238);
  for (double x = -2; x <= 2; x += 1)
    part(x, Floor, HalfLength - .08, .1, 1.05, .1, post);
  // The cockpit: low walls, corner posts, window frames and a roof.
  double mid = (-HalfLength + CabinBack) / 2, len = CabinBack + HalfLength;
  double tall = CabinRoof - Floor;
  for (double side : {-1., 1.}) {
    double x = side * (HalfBeam - .08);
    part(x, Floor, mid, .12, .95, -len, 0x6b5238);
    part(x, CabinRoof - .14, mid, .12, .14, -len, trim);
    for (double z : {-HalfLength + .06, CabinBack - .06, mid})
      part(x, Floor, z, .14, tall, .14, trim);
  }
  part(0, Floor, -HalfLength + .06, 2 * HalfBeam, .95, .12, 0x6b5238);
  part(0, CabinRoof - .14, -HalfLength + .06, 2 * HalfBeam, .14, .14, trim);
  for (double x : {-1.75, -.9, .9, 1.75})
    part(x, Floor + .95, -HalfLength + .06, .07, tall - .95, .07, trim);
  part(0, CabinRoof, mid, 2 * HalfBeam + .2, .14, -len + .2, 0x4b4134);
  part(0, CabinRoof - .4, CabinBack - .06, 2 * HalfBeam, .4, .12, trim);
}

// Lines from the balloon down to the deck.
static void rigging() {
  color(0x473c32);
  glBegin(GL_LINES);
  for (double side : {-1., 1.})
    for (double z : {-6.5, -3.5, 0., 3.5, 6.5}) {
      glVertex3d(side * 1.7, -2.9, z * 1.25);
      glVertex3d(side * (HalfBeam - .08),
                 z < CabinBack ? CabinRoof : Floor + 1.05, z);
    }
  glEnd();
}

// Propellers on outriggers at the stern, spinning with the throttle.
static void propellers(const Airship &s, int tick) {
  static double spin = 0;
  static int lastTick = 0;
  if (tick != lastTick) {
    spin += (.4 + 25 * abs(s.throttle)) * (s.power > 0); // idling, or driving
    lastTick = tick;
  }
  for (double side : {-1., 1.}) {
    part(side * 3, Floor + .6, 5.6, 1.2, .14, .14, 0x3a3f42);  // outrigger
    part(side * 3.6, Floor + .35, 5.9, .55, .6, .9, 0x554e40); // motor
    glPushMatrix();
    glTranslated(side * 3.6, Floor + .65, 6.4);
    glRotated(spin * side, 0, 0, 1);
    part(0, -1.05, 0, .14, 2.1, .06, 0x2d2b25);
    glRotated(90, 0, 0, 1);
    part(0, -1.05, 0, .14, 2.1, .06, 0x2d2b25);
    glPopMatrix();
  }
}

static void airship(const Game &g, int index, int tick) {
  auto &s = g.w.ships[index];
  glPushMatrix();
  glTranslated(s.x, s.y, s.z);
  glRotated(-s.yaw * 57.29578, 0, 1, 0);
  balloon(s.hull / MaxHull);
  rigging();
  deckAndCabin(s);
  helmConsole(s);
  engineRoom(s, tick);
  propellers(s, tick);
  for (int c = 1; c <= Cannons; c++) {
    double yaw = posts[c].facing, pitch = 0;
    bool flash = false;
    for (auto &[name, p] : g.people)
      if (p.aboard == index && p.station == c) {
        yaw = p.in.yaw;
        pitch = p.in.pitch;
        aimCannon(c, yaw, pitch);
        flash = p.fx == Cue::Cannon && p.toolDelay > 44;
      }
    deckCannon(c, yaw, pitch, flash);
  }
  glPopMatrix();
}

// --- Tanks (tank.hpp) -------------------------------------------------------
// Drawn in tank-local coordinates: x right, y up from the underside, gun
// along -z. A wreck is the same machine, burnt dark.
static void battleTank(const BattleTank &t, bool flash, int tick) {
  constexpr double HalfLength = Armor::HalfLength, HalfWidth = Armor::HalfWidth,
                   HullTop = Armor::HullTop, TurretTop = Armor::TurretTop,
                   PivotY = Armor::PivotY, PivotZ = Armor::PivotZ;
  bool dead = t.armor <= 0;
  auto paint = [&](int c) { return dead ? 0x2a2826 : c; };
  glPushMatrix();
  glTranslated(t.x, t.y, t.z);
  glRotated(-t.yaw * 57.29578, 0, 1, 0);
  // Tracks: a long dark band each side, with road wheels and links that
  // move as the tank rolls.
  for (double side : {-1., 1.}) {
    double x = side * (HalfWidth - .35);
    part(x, .05, 0, .66, .8, 2 * HalfLength - .2, 0x262624);
    part(x, .85, 0, .7, .06, 2 * HalfLength - .5, 0x3b3a36); // track top
    for (int k = 0; k < 6; k++)                              // road wheels
      part(x + side * .34, .12, -2.05 + k * .82, .04, .56, .56,
           paint(0x4a4c40));
    double roll = fmod(t.treads, .45);
    for (int k = 0; k < 12; k++) { // links on the top run
      double z = -HalfLength + .35 + fmod(k * .45 - roll + 5.4, 5.4) * .94;
      part(x, .9, z, .72, .05, .12, 0x1a1a19);
    }
  }
  // The hull: a lower box, sloped glacis plate, and engine deck.
  part(0, .4, 0, 2 * HalfWidth - 1.3, .95, 2 * HalfLength - .3,
       paint(0x5b6146));
  part(0, .9, -.2, 2 * HalfWidth, .45, 2 * HalfLength - 1.1, paint(0x646a4d));
  part(0, .75, -HalfLength + .45, 2 * HalfWidth - .2, .45, .7,
       paint(0x575c43));                              // glacis
  part(0, 1.35, 1.9, 1.8, .06, 1.1, paint(0x40432f)); // engine grille
  for (double side : {-1., 1.})                       // fenders and stowage
    part(side * (HalfWidth - .2), 1.35, .9, .4, .25, 1.8, paint(0x4f5440));
  part(-1.2, .95, -HalfLength + .2, .22, .16, .1, dead ? 0x222 : 0xffe9b0);
  part(1.2, .95, -HalfLength + .2, .22, .16, .1, dead ? 0x222 : 0xffe9b0);
  // The turret, turned and its gun raised.
  glTranslated(0, 0, PivotZ);
  glRotated(-t.turret * 57.29578, 0, 1, 0);
  part(0, HullTop, .15, 2.1, .75, 2.4, paint(0x687050));
  part(0, HullTop + .75, .3, 1.7, .2, 1.9, paint(0x5e6548));
  part(.45, TurretTop - .05, .7, .6, .12, .6, paint(0x4b5139)); // hatch
  part(-.5, TurretTop - .05, .9, .08, .7, .08, 0x2a2a28);       // aerial
  part(0, HullTop + .2, 1.4, 1.9, .5, .3, paint(0x4f5440));     // bustle rack
  glTranslated(0, PivotY, -.95);
  glRotated(t.gun * 57.29578, 1, 0, 0);
  part(0, -.25, -.2, .7, .5, .5, paint(0x50563f));     // mantlet
  part(0, -.11, -1.6, .22, .22, 2.8, paint(0x464b36)); // barrel
  part(0, -.15, -2.5, .3, .3, .55, paint(0x3d4130));   // fume extractor
  if (flash)
    part(0, -.4, -3.4, .8, .8, .8, 0xffd27a);
  glPopMatrix();
  if (dead && tick % 9 < 5) // still smouldering
    part(t.x, t.y + TurretTop + .3 + tick % 9 * .1, t.z, .3, .3, .3, 0x3a3836);
}

void armour(Game &g, const Player &p, int tick) {
  for (auto &t : g.w.tanksNear(p.x, p.z, 110)) {
    bool flash = false;
    for (auto &[name, d] : g.people)
      if (d.inTank && d.driving == t.id)
        flash = d.fx == Cue::Cannon && d.toolDelay > Armor::Reload - 8;
    if (p.inTank && p.driving == t.id && g.w.chase)
      continue;
    battleTank(t, flash, tick);
  }
}

void skyTraffic(Game &g, Player &p, int tick) {
  auto &w = g.w;
  glFogf(GL_FOG_START, 26);
  glFogf(GL_FOG_END, 91);
  for (int i = 0; i < int(w.ships.size()); ++i)
    if (w.ships[i].built)
      airship(g, i, tick);
  for (auto &shot : w.flights) {
    int elapsed = age(tick, shot.birth);
    if (shot.kind == Projectile::SupplyDrop) {
      double f = elapsed / 165.;
      double h = lerp(shot.start[1], shot.end[1] + .5, f * f);
      part(shot.start[0], h, shot.start[2], .56, .95, .56, 0x292f33);
      part(shot.start[0], h + .54, shot.start[2], .6, .24, .60, 0xf38d36);
      continue;
    }
    int travel = flightTicks(shot);
    if (elapsed >= travel)
      continue;
    if (shot.kind == Projectile::Cannonball || shot.kind == Projectile::Shell) {
      // The same arc the simulation followed: a straight line from muzzle
      // to impact, lifted by the drop gravity would have taken off it.
      // A tank shell is a bright tracer with a short smoke trail.
      bool shell = shot.kind == Projectile::Shell;
      for (int j = 0; j <= 5; j++) {
        double t = max(0., elapsed - j * (shell ? .5 : 1.5));
        double f = t / travel,
               rise = .5 * shotGravity(shot.kind) * t * (travel - t);
        double x = lerp(shot.start[0], shot.end[0] + .5, f),
               y = lerp(shot.start[1], shot.end[1] + .5, f) + rise,
               z = lerp(shot.start[2], shot.end[2] + .5, f);
        double r = shell ? (j ? .12 + .04 * j : .22) : j ? .22 + .06 * j : .3;
        part(x, y - r / 2, z, r, r, r,
             j       ? 0x8a8780
             : shell ? 0xffc65a
                     : 0x1c1d1f);
      }
      continue;
    }
    for (int j = 0; j <= 7; j++) {
      double t = max(0., (elapsed - j) / double(travel));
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

void riverSurface(const World &w, const Player &p, int clock) {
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
    if (w.coasts && w.sea(a, z) > 0)
      continue; // where the river meets the sea, seaSurface draws the water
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

// --- The sea -----------------------------------------------------------------
// The water surface is a flat sheet at WaterLevel made of 2 m squares. It
// only has to cover cells where the ground dips below the water: where the
// ground is higher, the sheet is hidden underneath it anyway.
//
// Deciding which squares are wet needs the ground height at many points,
// which is slow, so the answers are kept per 16 m tile and only a few new
// tiles are worked out each frame.
namespace {
constexpr int TileSize = 16, Square = 2, Squares = TileSize / Square;
struct WaterTile {
  // Water depth of each square in metres; 0 or less means dry.
  array<float, Squares * Squares> depth{};
  array<bool, Squares * Squares> marsh{}; // murky marsh water, not sea
};
map<pair<int, int>, WaterTile> waterTiles;

WaterTile measureTile(const World &w, int tx, int tz) {
  WaterTile t;
  int X = tx * TileSize, Z = tz * TileSize;
  // Ground height on a 1 m grid covering the tile and its far edges.
  float ground[TileSize + 1][TileSize + 1];
  for (int i = 0; i <= TileSize; i++)
    for (int j = 0; j <= TileSize; j++)
      ground[i][j] = w.relief(X + i, Z + j);
  for (int i = 0; i < Squares; i++)
    for (int j = 0; j < Squares; j++) {
      int x = X + i * Square, z = Z + j * Square;
      float lowest = 99, total = 0;
      for (int a = 0; a <= Square; a++)
        for (int b = 0; b <= Square; b++) {
          float g = ground[i * Square + a][j * Square + b];
          lowest = min(lowest, g);
          total += g;
        }
      double cx = x + 1, cz = z + 1;
      bool sea = w.sea(cx, cz) > 0,
           marsh = !sea && w.biome(cx, cz) == Biome::Marsh;
      // Rivers have their own surface (riverSurface), except at sea.
      // The ground surface lies about 1 m above relief().
      if (lowest + 1 >= WaterLevel || !(sea || marsh) ||
          (marsh && w.rivers && w.bank(cx, cz) < 2))
        continue;
      t.depth[i * Squares + j] = max(
          .05f, float(WaterLevel) - 1 - total / ((Square + 1) * (Square + 1)));
      t.marsh[i * Squares + j] = marsh;
    }
  return t;
}
} // namespace

void seaSurface(const World &w, const Player &p, int clock) {
  if (!w.coasts)
    return;
  // A different world (or seed) has different water: start over.
  static int lastSeed = 0;
  if (w.seed != lastSeed) {
    waterTiles.clear();
    lastSeed = w.seed;
  }
  int px = floor(p.x / TileSize), pz = floor(p.z / TileSize);
  const int reach = 4; // tiles each way: just past the fog
  // Work out up to three missing tiles, nearest first.
  int budget = 3;
  for (int ring = 0; ring <= reach && budget; ring++)
    for (int i = -ring; i <= ring && budget; i++)
      for (int j = -ring; j <= ring && budget; j++)
        if (max(abs(i), abs(j)) == ring &&
            !waterTiles.count({px + i, pz + j})) {
          waterTiles[{px + i, pz + j}] = measureTile(w, px + i, pz + j);
          budget--;
        }
  // Forget tiles far behind, so the cache does not grow forever.
  if (waterTiles.size() > 600)
    for (auto it = waterTiles.begin(); it != waterTiles.end();)
      it = max(abs(it->first.first - px), abs(it->first.second - pz)) > 12
               ? waterTiles.erase(it)
               : next(it);

  double t = clock / 60.;
  // Gentle swell: the sheet rises and falls a few centimetres, so the
  // waterline creeps up and down the beach.
  auto swell = [&](double x, double z) {
    return WaterLevel - .02 + .05 * sin(t * 1.1 + x * .21 + z * .13) +
           .025 * sin(t * 1.9 - x * .37 + z * .29);
  };
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glNormal3f(0, 1, 0);
  glBegin(GL_QUADS);
  for (int i = -reach; i <= reach; i++)
    for (int j = -reach; j <= reach; j++) {
      auto found = waterTiles.find({px + i, pz + j});
      if (found == waterTiles.end())
        continue;
      auto &tile = found->second;
      for (int a = 0; a < Squares; a++)
        for (int b = 0; b < Squares; b++) {
          float depth = tile.depth[a * Squares + b];
          if (depth <= 0)
            continue;
          double x = (px + i) * TileSize + a * Square,
                 z = (pz + j) * TileSize + b * Square;
          double shimmer =
              .9 + .06 * sin(x * .7 + t * 1.6) + .05 * cos(z * .9 - t * 1.3);
          if (tile.marsh[a * Squares + b])
            color(0x3e4a33, shimmer * .9, .9); // still, peaty water
          else if (depth < .45)                // breaking surf over the sand
            color(0x9fc4bd, shimmer * (.9 + .15 * sin(t * 1.1 + x * .21)), .62);
          else
            color(depth < 2.5 ? 0x3f7f80
                  : depth < 5 ? 0x2c5f6c
                              : 0x1e4659,
                  shimmer, .84);
          bool still = tile.marsh[a * Squares + b];
          for (auto [dx, dz] :
               {pair{0, 0}, {Square, 0}, {Square, Square}, {0, Square}}) {
            double y = still ? WaterLevel - .02 : swell(x + dx, z + dz);
            glVertex3d(x + dx, y, z + dz);
          }
        }
    }
  glEnd();
  glDisable(GL_BLEND);
}

void rainLines(const Player &p, int clock, double rain, bool snow) {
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

// A ring of stones around crossed logs; flames while it burns
// (Machine::charge is the burn time left).
static void campfire(const Machine &m, int clock) {
  for (int i = 0; i < 8; i++) {
    double a = i * .785398;
    part(.36 * cos(a), 0, .36 * sin(a), .16, .12, .14,
         i % 2 ? 0x77756f : 0x5d5b57);
  }
  for (int i = 0; i < 3; i++) {
    glPushMatrix();
    glRotated(i * 60 + 15, 0, 1, 0);
    glTranslated(0, .06, 0);
    glRotated(14, 1, 0, 0);
    part(0, 0, 0, .09, .09, .62, m.charge ? 0x3a2618 : 0x6b4a2e);
    glPopMatrix();
  }
  if (!m.charge)
    return;
  // Firelight on the ground: a warm disc, bright in the middle and fading
  // out, added on top of what is already drawn (additive blending).
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE);
  glDepthMask(GL_FALSE);
  float flicker = .85 + .15 * sin(clock * .37) * sin(clock * .23);
  glBegin(GL_TRIANGLE_FAN);
  color(0xff8a3a, 1, .45 * flicker);
  glVertex3d(0, .03, 0);
  color(0xff8a3a, 1, 0);
  for (int i = 0; i <= 24; i++)
    glVertex3d(3.2 * cos(i * .2618), .03, 3.2 * sin(i * .2618));
  glEnd();
  glDepthMask(GL_TRUE);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDisable(GL_BLEND);
  // Flickering flame tongues: each a thin triangle with a hot base.
  glDisable(GL_CULL_FACE);
  glBegin(GL_TRIANGLES);
  for (int i = 0; i < 9; i++) {
    double a = i * 2.4 + clock * .02, r = .05 + .1 * (i % 3),
           h = .35 + .25 * sin(clock * .21 + i * 1.7) * sin(clock * .13 + i);
    double x = r * cos(a), z = r * sin(a);
    color(0xffd25a);
    glVertex3d(x - .07 * sin(a), .08, z + .07 * cos(a));
    glVertex3d(x + .07 * sin(a), .08, z - .07 * cos(a));
    color(i % 2 ? 0xff6a1f : 0xd8381a);
    glVertex3d(x * .4, .12 + h, z * .4);
  }
  glEnd();
}

// A slipway with a hull growing on it: Machine::charge counts plates
// worked in, out of PlatesPerAirship.
static void shipyard(const Machine &m, int clock) {
  part(0, 0, 0, 1, .18, 1, 0x4f5a5c);
  part(0, .18, 0, .9, .04, .9, 0x6f8fa8);
  for (int s : {-1, 1})
    part(s * .42, .22, 0, .08, .6, .08, 0x7e8984);
  part(0, .78, 0, .92, .06, .08, 0xffb641);
  double done = min(1., m.charge / double(PlatesPerAirship));
  if (done > 0) // the keel and ribs of the ship, growing as plates arrive
    part(0, .24, 0, .2, .1 + .3 * done, .3 + .6 * done, 0x8c6a46);
  if (m.active) // welding spark
    part(.2 * sin(clock * .3), .5, .2 * cos(clock * .23), .05, .05, .05,
         0xfff4b0);
}

static void drawTorch(int clock) {
  part(0, 0, 0, .10, .61, .10, 0x90522c);
  part(0, .51, 0, .15, .14, .15, 0x452a21);
  glPushAttrib(GL_ENABLE_BIT);
  glDisable(GL_LIGHTING);
  double pulse = .04 * sin(clock * .37);
  part(0, .65, 0, .14, .13 + pulse, .14, 0xff7024);
  part(.015, .67, 0, .105, .19 - pulse, .105, 0xffba39);
  part(-.01, .65, 0, .075, .12, .16, 0xffed91);
  glPopAttrib();
}

void machinery(Game &g, Player &p) {
  auto &w = g.w;
  int clock = g.clock;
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
    if (b == GunTurret) {
      part(0, 0, 0, .96, .18, .96, 0x393f39);
      part(0, .18, 0, .63, .33, .63, 0x646b48);
      part(0, .51, 0, .72, .07, .72, 0xb48446);
      const Player *operatorView = nullptr;
      for (auto &[name, user] : g.people)
        if (user.turret == pos) {
          operatorView = &user;
          break;
        }
      glRotated(operatorView ? -operatorView->in.yaw * 57.29578 : -90 * m.dir,
                0, 1, 0);
      part(0, .58, 0, .53, .31, .72, 0x404943);
      for (int side : {-1, 1}) {
        part(.37 * side, .53, -.19, .19, .53, .27, 0x6d754d);
        part(.37 * side, 1.06, -.19, .19, .035, .27, 0xc4a263);
        part(.37 * side, .58, .26, .08, .22, .08, 0x783f22);
      }
      if (operatorView) {
        glTranslated(0, .78, 0);
        glRotated(clamp(operatorView->in.pitch, -.58, 1.45) * 57.29578, 1, 0,
                  0);
        glTranslated(0, -.78, operatorView->toolDelay > 7 ? .08 : 0);
      }
      for (int i = 0; i < 6; i++)
        part(0, .7, -.38 - i * .1, .19, .19, .1, i % 2 ? 0x383c3b : 0x9b7b45);
      part(0, .74, -.995, .12, .12, .035, 0x70f0d5);
      glPopMatrix();
      continue;
    }
    if (b == Torch) {
      drawTorch(clock);
      glPopMatrix();
      continue;
    }
    if (b == Forge) {
      // Stone hearth, recessed firebox, glowing coals and a low flue.
      part(0, 0, 0, .98, .16, .98, 0x534c47);
      part(0, .16, 0, .78, .45, .78, 0x292526);
      for (int i = 0; i < 4; ++i) {
        glRotated(90, 0, 1, 0);
        for (int j = 0; j < 3; ++j)
          part(.365, .16 + j * .15, .365, .21, .143, .21,
               (i + j) % 2 ? 0x817167 : 0x706562);
        part(0, .18, .4, .51, .26, .04, m.active ? 0xcd4617 : 0x211819);
        for (int j = -2; j <= 2; ++j)
          part(j * .092, .18, .43, .08,
               m.active ? .14 + .07 * sin(clock * .18 + j * 4) : .06, .05,
               m.active ? 0xffbd44 : 0x493830);
        part(0, .47, .4, .54, .14, .14, 0x92614c);
      }
      part(0, .61, 0, .97, .1, .97, 0x615854);
      part(0, .71, 0, .69, .13, .69, 0x897464);
      part(0, .84, 0, .52, .14, .52, 0x554945);
      part(0, .98, 0, .36, .01, .36, 0x282127);
      glPopMatrix();
      continue;
    }
    if (b == Campfire || b == Shipyard) {
      if (b == Campfire)
        campfire(m, clock);
      else
        shipyard(m, clock);
      glPopMatrix();
      continue;
    }
    if (b >= Solar) {
      if (b == Door || b == Window || b == Bench) {
        glRotated(90 * m.dir, 0, 1, 0);
        if (b == Bench) {
          for (int side : {-1, 1}) {
            for (int end : {-1, 1})
              part(side * .38, 0, end * .29, .13, .72, .13, 0x744428);
            part(0, .16, side * .29, .84, .1, .08, 0x895031);
          }
          for (int i = -1; i <= 1; ++i)
            part(0, .69, i * .3, 1, .115, .294, i ? 0xb47a42 : 0xc48e51);
          part(-.14, .806, 0, .48, .012, .51, 0x365475);
          for (int i = -1; i <= 1; ++i)
            part(-.14, .819, .115 * i, .32, .005, .018, 0xe1d5ab);
          part(.29, .806, 0, .22, .1, .32, steel);
          part(.29, .906, 0, .14, .06, .22, black);
          part(0, .805, -.39, .98, .11, .08, 0x72462b);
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
Point socketPoint(Cell p, bool output, int pin) {
  if (pin >= 0)
    return {p[0] + .14, p[1] + 1.045, p[2] + (pin ? .82 : .18)};
  return {p[0] + (output ? .81 : .19), p[1] + 1.045, p[2] + .84};
}
void wires(World &w, const Player &p, int clock, bool editing) {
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
// Both cameras use the same grip origin and item geometry.
struct HandMotion {
  double thrust = 0, kick = 0, swing = 0;
};
static HandMotion handMotion(const Player &p, int clock, Tool tool) {
  static int serial = -1, start = -1;
  if (serial != p.serial) {
    start = serial < 0 ? -1 : clock;
    serial = p.serial;
  }
  HandMotion pose;
  if (p.mining.ticks) {
    pose.swing = .5 - .5 * cos(p.mining.ticks * .35);
    return pose;
  }
  if (start < 0)
    return pose;
  double t = age(clock, start) / double(TicksPerSecond);
  if (t >= .55) {
    start = -1;
    return pose;
  }
  auto pulse = [t](double peak, double duration) {
    if (t >= duration)
      return 0.;
    if (t < peak)
      return sin(1.570796 * t / peak);
    return .5 + .5 * cos(3.141593 * (t - peak) / (duration - peak));
  };
  if (tool == Tool::Spear && p.fx == Cue::Spear)
    pose.thrust = pulse(.13, .48);
  if ((tool == Tool::Rifle || frontGun(tool)) &&
      (p.fx == Cue::Rifle || p.fx == Cue::RifleImpact))
    pose.kick = pulse(.04, .3);
  if ((isSword(tool) && p.fx == Cue::Sword) ||
      (tool == Tool::Knife && p.fx == Cue::Knife) ||
      ((tool == Tool::None || isPick(tool) || isHatchet(tool)) &&
       (p.fx == Cue::Break || p.fx == Cue::Place || p.fx == Cue::Wood)))
    pose.swing = pulse(.09, .32);
  return pose;
}

static void heldItem(const Player &p, Tool tool, HandMotion pose, int clock) {
  if (!p.hasTool(tool))
    return;
  if (tool == Tool::None) {
    int b = p.in.slot;
    if (b <= Air || b >= Count || (!p.creative && !hasRecipe(b) && !p.bag[b]))
      return;
    glRotated(22, 0, 1, 0);
    if (b == Electronics) {
      part(0, .05, 0, .24, .03, .18, 0x21776a);
      part(0, .08, 0, .1, .04, .1, 0x273344);
      for (int i = -2; i <= 2; i++)
        part(.04 * i, .07, .08, .02, .012, .04, 0xffc462);
    } else if (b == Scrap) {
      part(0, .04, 0, .23, .035, .14, 0x934d34);
      glRotated(-30, 0, 1, 0);
      part(0, .075, 0, .09, .04, .25, 0x95a4a5);
      part(.035, .11, 0, .02, .025, .24, 0xd2c7ab);
    } else if (b == Torch) {
      if (!p.creative && !p.bag[Torch])
        return;
      glTranslated(0, -.15, 0);
      glScaled(.62, .62, .62);
      drawTorch(clock);
    } else if (b == Ingot || b == Plate) {
      part(0, .06, 0, .26, b == Plate ? .04 : .11, .16,
           b == Plate ? 0x829aa5 : 0xdad1bb);
    } else if (b == Sticks) {
      for (int i = -1; i <= 1; i++)
        part(.034 * i, -.12, 0, .032, .33 + i * .03, .035, 0x98623d);
    } else if (isMachine(b)) {
      // The selected construction plan, folded over the palm.
      part(0, .06, 0, .24, .028, .3, 0x365475);
      part(0, .09, 0, .16, .01, .19, 0xe4dbbb);
      part(0, .101, 0, .12, .01, .15, finishes[b - Generator]);
    } else {
      part(0, .05, 0, .19, .19, .19, 0xffffff, blockTexture(b));
    }
  } else if (isPick(tool) || isHatchet(tool)) {
    int metal = isStoneTool(tool) ? 0x717574 : 0xb2cddd;
    int edge = isStoneTool(tool) ? 0xaaa99d : 0xf4fcff;
    glRotated(18 + 42 * pose.swing, 1, 0, 0);
    glRotated(-10, 0, 0, 1);
    glRotated(40, 0, 1, 0);
    part(0, -.15, 0, .05, .63, .054, 0x975933);
    part(0, -.14, 0, .055, .19, .058, 0x553227);
    part(0, .39, 0, .104, .08, .14, metal);
    if (isPick(tool)) {
      for (int side : {-1, 1})
        for (int i = 1; i <= 4; i++)
          part(0, .39 - .007 * i * i, side * (.055 + i * .042), .09 - i * .014,
               .08 - i * .009, .055, i == 4 ? edge : metal);
    } else {
      part(0, .34, -.1, .08, .14, .15, metal);
      part(0, .30, -.18, .05, .19, .043, edge);
    }
  } else if (isSword(tool)) {
    glScaled(.82, .82, .82);
    glRotated(25 + 27 * pose.swing, 1, 0, 0);
    glRotated(-13 + 56 * pose.swing, 0, 0, 1);
    part(0, -.16, 0, .056, .3, .054, 0x744332);
    part(0, -.18, 0, .078, .048, .078, 0xbd8743);
    part(0, .11, 0, .245, .043, .075, 0xe6a952);
    part(0, .09, 0, .074, .081, .089, 0x327d78);
    part(0, .153, 0, .09, .59, .04, isStoneTool(tool) ? 0x727675 : 0x91adbe);
    part(-.028, .153, 0, .026, .59, .048,
         isStoneTool(tool) ? 0xbdbbb0 : 0xeff6eb);
    for (int i = 0; i < 3; i++)
      part(0, .743 + .034 * i, 0, .075 - .024 * i, .035, .035, 0xe2eeee);
  } else if (tool >= Tool::Berries && tool <= Tool::PumpPlan) {
    if (tool == Tool::Flask || tool == Tool::PumpPlan) {
      part(0, -.04, 0, .13, .21, .11, 0x458392);
      part(0, .12, 0, .14, .035, .12, 0x89dfd3);
      part(0, .17, 0, .07, .04, .07, 0xc9dedd);
      if (tool == Tool::PumpPlan)
        part(0, .21, 0, .22, .04, .06, 0x99542f);
    } else {
      int tint = tool == Tool::Seeds  ? 0x9fcb70
                 : tool == Tool::Meal ? 0xffb64e
                                      : 0xe56348;
      part(0, .04, 0, .17, .1, .14, tint);
      part(0, .14, 0, .11, .04, .09, tint);
      if (tool == Tool::Berries || tool == Tool::Seeds)
        part(.035, .18, 0, .09, .03, .04, 0x72a958);
    }
  } else if (tool == Tool::Wiring) {
    part(0, -.05, 0, .11, .23, .09, 0x2c4243);
    part(0, .12, 0, .116, .04, .096, 0x5de6cc);
    for (int side : {-1, 1})
      part(.032 * side, .18, 0, .025, .085, .025, 0xefa750);
  } else if (tool == Tool::Spear) {
    glRotated(29 - 21 * pose.thrust, 1, 0, 0);
    part(0, -.024, -.35, .048, .048, 1.84, 0x99542f);
    part(0, -.027, -.35, .052, .009, 1.82, 0x583423);
    for (int i = 0; i < 5; ++i)
      part(0, -.033, -1.08 - i * .038, .066, .066, .032,
           i % 2 ? 0x63342b : 0xe0ad62);
    part(0, -.04, -1.04, .08, .08, .04, 0xb5392e);
    for (int i = 0; i < 6; ++i) {
      double w = .024 * (6 - i);
      part(0, -.025, -1.29 - i * .045, w, .05, .046, 0x869ea7);
      part(0, .025, -1.29 - i * .045, w * .48, .014, .046, 0xe2f1ef);
    }
  } else if (tool == Tool::AK47) {
    glRotated(5 + pose.kick * 13, 1, 0, 0);
    glTranslated(-.03, .055, -.13);
    part(0, 0, .23, .085, .1, .36, 0x853c20);
    part(0, .04, .015, .102, .109, .32, 0x272e34);
    part(0, .145, .02, .08, .022, .32, 0x525a5c);
    for (int j = 0; j < 5; j++)
      part(0, .02 - j * .041, -.07 - j * j * .005, .066, .05, .135, 0x303436);
    part(0, .072, -.27, .093, .08, .24, 0xb45627);
    part(0, .12, -.32, .053, .055, .37, 0x343636);
    part(0, .079, -.54, .046, .045, .37, 0x212528);
    part(0, .12, -.65, .03, .075, .044, 0x282c2d);
    if (pose.kick > .65)
      part(0, .04, -.765, .12, .12, .15, 0xffdf86);
  } else if (frontGun(tool)) {
    bool shortGun = tool == Tool::SparkPistol;
    glRotated(7 + pose.kick * (shortGun ? 18 : 10), 1, 0, 0);
    part(0, -.1, .06, .084, .22, .105, 0x6d3725);
    part(0, .065, 0, .145, .105, .32, 0x454b47);
    part(0, .16, -.02, .14, .022, .28, 0xc89d58);
    if (!shortGun) {
      part(0, .03, .25, .115, .155, .36, 0x86472b);
      part(0, .054, -.33, .12, .09, .43, 0x995634);
      part(.097, .06, -.09, .085, .155, .17, 0x666942);
    }
    for (int i = 0; i < (shortGun ? 4 : 9); i++)
      part(0, .115, -.17 - .056 * i, .086, .085, .056,
           i % 2 ? 0x343b3b : 0xb78945);
    for (int i = 0; i < 3; i++)
      part(-.074, .09, -.09 + i * .052, .01, .052, .025,
           shortGun ? 0x7be4d5 : 0xffb64e);
    if (pose.kick > .65)
      part(0, .095, shortGun ? -.42 : -.71, .12, .12, .16, 0xffe287);
  } else if (tool == Tool::Rifle) {
    glRotated(8 + 9 * pose.kick, 1, 0, 0);
    glTranslated(0, .07, -.07);
    part(0, -.04, .04, .105, .14, .48, 0x78432c);
    part(0, -.01, -.34, .085, .08, .36, 0xa66439);
    part(0, .045, -.36, .055, .055, .92, 0x303940);
    part(0, .055, -.09, .081, .08, .22, 0x48525a);
    part(0, .056, -.19, .084, .085, .025, 0xdca85b);
    part(0, .09, -.77, .017, .035, .025, 0xdca85b);
  } else if (tool == Tool::Knife) {
    glTranslated(0, .1, 0);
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
    int c = tool == Tool::Pulse ? 0x64f4ff : 0xcb95ff;
    part(0, .035, 0, .181, .028, .34, c);
    for (int i = 0; i < (tool == Tool::Pulse ? 2 : 4); i++)
      part(0, -.055, -.19 - i * .042, .135, .135, .028, c);
    part(0, -.025, .20, .095, .055, .025, c);
  }
}

// First-person view model of the held tool, plus the flash of its last shot.
void arcadeView(const Player &p, int clock, Tool tool) {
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
  HandMotion pose = handMotion(p, clock, tool);
  double step = p.in.keys & Move::Walking ? sin(clock * .16) : 0;
  double bob = .007 * sin(clock * .055) + .017 * abs(step);
  glClear(GL_DEPTH_BUFFER_BIT);
  glPushMatrix();
  glLoadIdentity();
  double recoil = kind != Cue::None && t < .14 ? .045 : 0;
  glTranslated(.34 + .018 * step - .18 * pose.thrust - .09 * pose.swing,
               -.32 + bob + .095 * pose.thrust + .025 * pose.kick,
               -.64 + recoil + .085 * pose.kick - .31 * pose.thrust -
                   .12 * pose.swing);
  glRotated(14 - 10 * pose.thrust, 0, 1, 0);
  glRotated(-35 * pose.swing, 1, 0, 0);
  // Your own robot arm: an armoured forearm with a lit hydraulic line, a
  // dark wrist and a jointed hand, in your avatar's colours.
  Avatar me = Avatar::unpack(p.in.avatar);
  glPushMatrix();
  glRotated(24, 1, 0, 0);
  part(0, -.095, .29, .16, .16, .44, me.plating());
  part(0, .066, .29, .035, .012, .36, me.glow());
  part(0, -.09, .12, .14, .14, .09, me.trim());
  glPopMatrix();
  part(0, -.075, 0, .15, .15, .19, me.trim());
  part(0, -.04, -.1, .13, .05, .06, me.plating());
  part(-.068, .012, -.025, .05, .07, .1, me.trim());
  heldItem(p, tool, pose, clock);
  glPopMatrix();
}

void survivor(const string &name, const Player &b, int clock, Tool tool,
              bool local, double heading) {
  struct Gait {
    double x = 0, z = 0, phase = 0;
    int moved = -100;
  };
  static map<string, Gait> gait;
  auto &s = gait[name];
  // Aboard, steps are measured on the deck: the ship's flight is not walking.
  double wx = b.aboard >= 0 ? b.deck[0] : b.x,
         wz = b.aboard >= 0 ? b.deck[2] : b.z;
  double dist = hypot(s.x - wx, s.z - wz);
  if (dist > .001) {
    if (dist < 1)
      s.moved = clock;
    s.phase += min(.7, dist) * 3.3;
    s.x = wx;
    s.z = wz;
  }
  double arm = s.moved >= 0 && age(clock, s.moved) < 10 ? sin(s.phase) * 30 : 0;
  HandMotion pose = local ? handMotion(b, clock, tool) : HandMotion{};
  double breath = .009 * sin(clock * .055);
  bool carry = local && b.hasTool(tool) && b.in.slot != Air &&
               (tool != Tool::None || b.creative || isMachine(b.in.slot) ||
                b.bag[b.in.slot]);
  RobotPose look;
  look.clock = clock;
  look.breath = breath;
  look.stride = arm;
  look.headPitch = b.in.pitch * 36;
  for (int side : {-1, 1}) {
    int i = side > 0;
    bool holding = i && carry;
    look.shoulder[i] = holding ? 20 - arm * .2 + b.in.pitch * 32 +
                                     55 * pose.thrust + 28 * pose.swing -
                                     9 * pose.kick
                               : -side * arm;
    look.elbow[i] = holding ? 62 - 47 * pose.thrust + 12 * pose.kick : 8;
  }
  if (carry) {
    look.rightRoll = 18;
    double shoulder = look.shoulder[1], elbow = look.elbow[1];
    // Turn the held item back to face forward from the hand.
    look.hand = [&, shoulder, elbow] {
      glRotated(-shoulder - elbow + b.in.pitch * 55 - arm * .15 -
                    32 * pose.swing,
                1, 0, 0);
      glRotated(-18, 0, 0, 1);
      // Fan the resting item out past the shoulder in the chase view.
      if (tool == Tool::Spear) {
        glRotated(-23 * (1 - pose.thrust), 0, 1, 0);
        glRotated(15 * (1 - pose.thrust), 1, 0, 0);
      }
      heldItem(b, tool, pose, clock);
    };
  }
  glPushMatrix();
  glTranslated(b.x, b.y, b.z);
  glRotated(-(b.in.yaw + heading) * 57.29578, 0, 1, 0);
  robot(Avatar::unpack(b.in.avatar), look);
  glPopMatrix();
}
