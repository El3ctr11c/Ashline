// ===========================================================================
//  scene.cpp  —  3D objects that are not part of a chunk mesh
// ===========================================================================
//  These change every frame (airships move, machines animate, rain falls),
//  so they are drawn directly instead of being baked into display lists.
#include "render_parts.hpp"
using namespace std;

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
void skyTraffic(Game &g, Player &p, int tick) {
  auto &w = g.w;
  glFogf(GL_FOG_START, 26);
  glFogf(GL_FOG_END, 91);
  for (int i = 0; i < int(w.ships.size()); ++i) {
    if ((i == p.helm && !w.chase) || !w.ships[i].built)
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

void machinery(World &w, Player &p, int clock) {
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

void survivor(const string &name, const Player &b, int clock) {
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
