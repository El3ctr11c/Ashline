// ===========================================================================
//  particles.cpp  —  small short-lived specks: debris, smoke, sparks, pollen
// ===========================================================================
//  A particle is a point with a velocity, a colour and a lifetime. Every
//  frame each one moves, maybe falls, and fades; dead ones are removed.
//  They are purely visual and local: nothing here is simulated by the
//  server, saved, or sent over the network.
//
//  Particles are drawn as small squares that always face the camera
//  ("billboards"). The camera's right and up directions are read back from
//  OpenGL's modelview matrix, whose first two rows hold them.
#include "render/render_parts.hpp"
#include <chrono>
#include <random>
using namespace std;

namespace {
struct Particle {
  Point pos, vel;      // metres, metres per second
  float age = 0, life; // seconds
  float size;          // metres
  int color;
  float gravity;     // metres per second squared, downward
  bool glow = false; // drawn additive (sparks, fireflies)
};
vector<Particle> particles;
mt19937 rng(7);
float random(float lo, float hi) {
  return uniform_real_distribution<float>(lo, hi)(rng);
}

// A puff of debris where a block was broken or placed.
void debris(Cell at, int color, int count) {
  for (int i = 0; i < count; i++)
    particles.push_back({{at[0] + random(.2, .8), at[1] + random(.2, .8),
                          at[2] + random(.2, .8)},
                         {random(-1.6, 1.6), random(.5, 3), random(-1.6, 1.6)},
                         0,
                         random(.5, .9),
                         random(.05, .1),
                         color,
                         9.8});
}

// Seconds since the previous call, at most 0.1 (so a long pause does not
// fling everything across the map).
float frameSeconds() {
  using Clock = chrono::steady_clock;
  static auto last = Clock::now();
  auto now = Clock::now();
  float dt = chrono::duration<float>(now - last).count();
  last = now;
  return min(dt, .1f);
}
} // namespace

// A chipped rim, shaded inner lip and dark core give each impact depth.
// Only draw the front side, with depth testing against the intact scene.
static void drawImpacts(const World &w, const Player &eye) {
  if (w.impacts.empty())
    return;
  glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_POLYGON_BIT);
  glDisable(GL_CULL_FACE);
  glDepthMask(GL_FALSE);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(-1, -2);
  for (auto &m : w.impacts) {
    auto [x, y, z] = m.point;
    auto [a, b, c] = m.normal;
    if ((eye.x - x) * a + (eye.y + 1.6 - y) * b + (eye.z - z) * c <= 0 ||
        hypot(eye.x - x, eye.y - y, eye.z - z) > 58)
      continue;
    double h = hypot(a, c);
    Point u = h < 1e-6 ? Point{1, 0, 0} : Point{c / h, 0, -a / h};
    Point v{b * u[2], c * u[0] - a * u[2], -b * u[0]};
    auto vertex = [&](int i, double scale) {
      double angle = i * 6.283185307 / 12;
      double r = m.radius * scale * (1 + .14 * sin(13 * (i % 12) + x * 4 + z));
      double t = r * cos(angle), s = r * sin(angle);
      glVertex3d(x + t * u[0] + s * v[0] + a * .006, y + s * v[1] + b * .006,
                 z + t * u[2] + s * v[2] + c * .006);
    };
    glBegin(GL_TRIANGLE_FAN);
    color(0x0b0908);
    vertex(0, 0);
    for (int i = 0; i <= 12; i++)
      vertex(i, .66);
    glEnd();
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= 12; i++) {
      color(i < 6 ? 0x261b14 : 0x92735a);
      vertex(i, .66);
      color(i < 6 ? 0x695340 : 0xc4a984);
      vertex(i, 1);
    }
    glEnd();
  }
  glPopAttrib();
}

void updateParticles(Game &g, const Player &eye) {
  drawImpacts(g.w, eye);
  float dt = frameSeconds();

  // Effects players caused since last frame (Player::serial changes).
  static map<string, int> seen;
  for (auto &[name, p] : g.people) {
    auto [it, first] = seen.try_emplace(name, p.serial);
    if (first || it->second == p.serial)
      continue;
    it->second = p.serial;
    if (p.fx == Cue::RifleImpact) {
      auto [x, y, z] = p.impact;
      Point center{x + .5, y + .5, z + .5};
      for (auto it = g.w.impacts.rbegin(); it != g.w.impacts.rend(); ++it)
        if (it->cell == p.impact) {
          for (int i = 0; i < 3; i++)
            center[i] = it->point[i] + .045 * it->normal[i];
          break;
        }
      particles.push_back({center, {}, 0, .12f, .3f, 0xffdb88, 0, true});
      for (int i = 0; i < 14; ++i)
        particles.push_back({center,
                             {random(-3, 3), random(-2, 3), random(-3, 3)},
                             0, random(.16, .32), random(.04, .09),
                             i % 2 ? 0xff963a : 0xffefb5, 5, true});
      debris(p.impact, 0x957460, 7);
    } else if (p.fx == Cue::Break)
      debris(p.impact, rng() % 2 ? 0x7d7a73 : 0x6e4d34, 14);
    else if (p.fx == Cue::Wood)
      debris(p.impact, 0x9a6b3f, 10);
    else if (p.fx == Cue::Place)
      debris(p.impact, 0xcfc7b4, 5);
  }

  // Lit campfires near the camera smoke and spark.
  for (auto &[c, m] : g.w.machines) {
    if (m.type != Campfire || !m.charge || abs(c[0] - eye.x) > 40 ||
        abs(c[2] - eye.z) > 40)
      continue;
    if (random(0, 1) < dt * 12) // smoke: faint wisps that drift apart
      particles.push_back(
          {{c[0] + .5 + random(-.15, .15), c[1] + .9,
            c[2] + .5 + random(-.15, .15)},
           {random(-.35, .35), random(.7, 1.1), random(-.35, .35)},
           0,
           random(2.5, 4),
           random(.04, .07),
           rng() % 2 ? 0x6d6a66 : 0x8a8782,
           -.05f});
    if (random(0, 1) < dt * 9) // sparks: bright, fast, short
      particles.push_back({{c[0] + .5, c[1] + .35, c[2] + .5},
                           {random(-.4, .4), random(1.5, 3), random(-.4, .4)},
                           0,
                           random(.5, 1.1),
                           .035,
                           rng() % 2 ? 0xffc14a : 0xff7a2a,
                           -.4f,
                           true});
  }

  // Ambient specks around the camera: pollen by day, fireflies at night.
  bool night = cos(g.w.sunTime(g.clock) * 6.283185307 / dayTicks) < -.2;
  if (random(0, 1) < dt * (night ? 3 : 5)) {
    Point at{eye.x + random(-12, 12), eye.y + random(.5, 4),
             eye.z + random(-12, 12)};
    if (!g.w.get({int(floor(at[0])), int(floor(at[1])), int(floor(at[2]))}))
      particles.push_back(
          {at,
           {random(-.2, .2), random(-.05, .08), random(-.2, .2)},
           0,
           random(4, 7),
           night ? .045f : .03f,
           night ? 0xd6ff7a : 0xfff1c4,
           0,
           night});
  }

  // Move, fall, age, and drop the dead.
  for (auto &p : particles) {
    p.age += dt;
    p.vel[1] -= p.gravity * dt;
    for (int i = 0; i < 3; i++)
      p.pos[i] += p.vel[i] * dt;
    if (p.gravity > 0 && // debris bounces to rest on the ground
        g.w.get({int(floor(p.pos[0])), int(floor(p.pos[1])),
                 int(floor(p.pos[2]))})) {
      p.pos[1] = floor(p.pos[1]) + 1;
      p.vel = {p.vel[0] * .4, -p.vel[1] * .25, p.vel[2] * .4};
    }
  }
  erase_if(particles, [](auto &p) { return p.age >= p.life; });
  if (particles.size() > 3000) // never let them pile up
    particles.erase(particles.begin(), particles.begin() + 500);
}

void drawParticles() {
  if (particles.empty())
    return;
  float m[16];
  glGetFloatv(GL_MODELVIEW_MATRIX, m);
  Point right{m[0], m[4], m[8]}, up{m[1], m[5], m[9]};
  glEnable(GL_BLEND);
  glDepthMask(GL_FALSE); // see-through specks must not hide each other
  for (int pass : {0, 1}) {
    // Pass 0: ordinary blending. Pass 1: glowing ones add light.
    glBlendFunc(GL_SRC_ALPHA, pass ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_QUADS);
    for (auto &p : particles) {
      if (p.glow != bool(pass))
        continue;
      float t = p.age / p.life;
      // Fade in quickly, out slowly; smoke also grows as it rises.
      float alpha = min(1.f, t * 8) * (1 - t);
      float s = p.size * (p.gravity < 0 && !p.glow ? 1 + 1.5 * t : 1);
      if (p.glow) // flicker
        alpha *= .6f + .4f * sin(p.age * 11 + p.pos[0] * 7);
      else if (p.gravity < 0)
        alpha *= .35f; // smoke is a thin haze, not a solid puff
      color(p.color, 1, alpha);
      for (int corner = 0; corner < 4; corner++) {
        float a = corner == 1 || corner == 2 ? s : -s, b = corner >= 2 ? s : -s;
        glVertex3d(p.pos[0] + a * right[0] + b * up[0],
                   p.pos[1] + a * right[1] + b * up[1],
                   p.pos[2] + a * right[2] + b * up[2]);
      }
    }
    glEnd();
  }
  glDepthMask(GL_TRUE);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDisable(GL_BLEND);
}
