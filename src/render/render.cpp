// ===========================================================================
//  render.cpp  —  one frame, from camera setup to HUD
// ===========================================================================
//  draw() is called once per frame by the client. In order it:
//    1. updates chunk meshes near the player            (chunks.cpp)
//    2. sets up the camera, sky, fog and light
//    3. draws the 3D world: chunks, airships, wildlife,
//       water, machines, wires, other players, rain      (scene.cpp)
//    4. switches to 2D and draws the HUD or a menu      (hud.cpp)
#include "render/render.hpp"
#include "client/menu.hpp"
#include "client/profile.hpp"
#include "render/render_parts.hpp"
#include "render/sky.hpp"
#include "sim/tank.hpp"
using namespace std;

static bool reduced = false; // F3: fewer weather effects
void setWeather(bool low) { reduced = low; }

void draw(Game &g, string id, int width, int height, const ViewOptions &view,
          const Frontend *panel) {
  const Tool tool = view.tool;
  const bool titleView = view.titleView;
  auto &w = g.w;
  auto &p = g.people.at(id);
  // Leaving the title view: rebuild every chunk for the new world.
  static bool wasTitle = false;
  {
    PROFILE("chunks: update");
    updateChunks(w, chunkOf(p.feet()), wasTitle && !titleView);
  }
  wasTitle = titleView;

  bool under = (w.swimming(p.x, p.y, p.z) && p.y + 1.6 < 17) ||
               w.fluidSurface(p.x, p.y + 1.6, p.z) > p.y + 1.6;
  Atmosphere sky(g.clock, w.sunTime(g.clock), reduced, under);
  float light = sky.light;
  double rain = sky.rain;
  auto &fog = sky.fog;
  beginRetro(width, height); // the 3D view is drawn small (retro.cpp)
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
  // In a tank the view is over the turret, or (F1) through the gun sight.
  const BattleTank *tank = nullptr;
  if (auto it = w.tanks.find(p.driving); p.inTank && it != w.tanks.end())
    tank = &it->second;
  const bool sight = tank && w.chase;
  const bool chase = (p.piloting() && w.chase) || (tank && !sight);
  auto zone = w.biome(floor(p.x), floor(p.z));
  bool snow = w.snowy(floor(p.x), floor(p.z), w.height(floor(p.x), floor(p.z)));
  string region = w.biomes ? regionNames[int(zone)] : "VALLEY";
  // Aboard an airship or in a tank the look direction is relative to it.
  double heading = p.aboard >= 0 ? w.ships[p.aboard].yaw : tank ? tank->yaw : 0;
  double yaw = p.in.yaw + heading;
  double pitch = chase ? clamp(p.in.pitch - .39, -1.48, -.15) : p.in.pitch;
  Player eye = p;
  if (p.operatingTurret()) {
    eye.turretView();
    pitch = eye.in.pitch;
  }
  if (chase && !tank) {
    // Orbit the hull center, raising the camera above intersecting terrain.
    double far = 34, lift = 5;
    eye.x -= far * sin(yaw) * cos(pitch);
    eye.z += far * cos(yaw) * cos(pitch);
    eye.y += lift - far * sin(pitch);
    while (eye.y < 64 &&
           w.get({int(floor(eye.x)), int(floor(eye.y + 1)), int(floor(eye.z))}))
      eye.y++;
    pitch = atan2(p.y + lift - eye.y, hypot(eye.x - p.x, eye.z - p.z)) - .065;
  }
  if (tank) {
    // Centre both cameras on the same point. Clip the chase boom against
    // walls instead of jumping the camera to the top of a building.
    Point pivot = Armor::toWorld(*tank, {0, Armor::PivotY, Armor::PivotZ});
    pitch = clamp(p.in.pitch, Armor::GunLow, Armor::GunHigh);
    Point forward{sin(yaw) * cos(pitch), sin(pitch), -cos(yaw) * cos(pitch)};
    Point camera = pivot;
    if (chase) {
      for (int i = 0; i <= 40; i++) {
        double d = i * .25;
        Point next{pivot[0] - d * forward[0],
                   pivot[1] + 1.6 + d * (.22 - forward[1]),
                   pivot[2] - d * forward[2]};
        int b = w.get(cellAt(next));
        if (b && !isLeaves(b) && !isLitter(b) && !isFluid(b))
          break;
        camera = next;
      }
      pitch = atan2(pivot[1] + 25 * forward[1] - camera[1],
                    hypot(pivot[0] + 25 * forward[0] - camera[0],
                          pivot[2] + 25 * forward[2] - camera[2]));
    }
    eye.x = camera[0];
    eye.y = camera[1] - 1.6;
    eye.z = camera[2];
  }
  bool external = view.camera != CameraView::FirstPerson &&
                  !p.operatingTurret() && !chase && !titleView && !tank;
  const bool front = external && view.camera == CameraView::Front;
  if (external) {
    if (front) {
      yaw += 3.14159265;
      pitch = -.16 - clamp(p.in.pitch, -.8, .8) * .6;
    }
    // Trace from the shoulder or upper chest toward the camera.
    double dir[3] = {sin(yaw) * cos(pitch), sin(pitch), -cos(yaw) * cos(pitch)};
    double offset = front ? 0 : .55;
    double head[3] = {p.x + offset * cos(yaw), p.y + (front ? 1.43 : 1.85),
                      p.z + offset * sin(yaw)};
    double back = 0, distance = front ? 1.05 : 4;
    while (back < distance) {
      double next = min(distance, back + .05);
      Cell c{int(floor(head[0] - dir[0] * next)),
             int(floor(head[1] - dir[1] * next)),
             int(floor(head[2] - dir[2] * next))};
      if (int b = w.get(c); b && !isLitter(b) && !isCrop(b) && !isFluid(b))
        break;
      back = next;
    }
    if (back < distance)
      back = max(0., back - .18);
    if (p.aboard >= 0) // under the balloon: keep the camera off its skin
      back = min(back, front ? 1.05 : 3.2);
    if (front && back < .55) {
      // There is no space between the face and a wall.
      external = false;
      yaw = p.in.yaw + heading;
      pitch = p.in.pitch;
    } else {
      eye.x = head[0] - dir[0] * back;
      eye.y = head[1] - dir[1] * back - 1.6;
      eye.z = head[2] - dir[2] * back;
    }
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
  sky.lightScene(); // sun or moon, plus sky light in the shadows
  {
    // Keep the nearest lights without sorting every machine in the world.
    int used = 0;
    if (tool == Tool::None && p.in.slot == Torch &&
        (p.creative || p.bag[Torch]))
      Atmosphere::fireLight(used++, p.x, p.y + 1.45, p.z, g.clock);
    array<pair<double, Cell>, Atmosphere::fireLights> fires;
    for (auto &f : fires)
      f.first = 40;
    for (auto &[c, m] : w.machines) {
      if (m.type != Torch && !(m.type == Campfire && m.charge))
        continue;
      pair<double, Cell> candidate{
          hypot(c[0] + .5 - p.x, c[1] + .7 - p.y, c[2] + .5 - p.z), c};
      for (auto &f : fires)
        if (candidate.first < f.first)
          swap(candidate, f);
    }
    for (auto &[distance, c] : fires) {
      if (distance >= 40 || used == Atmosphere::fireLights)
        break;
      Atmosphere::fireLight(used++, c[0] + .5, c[1] + .7, c[2] + .5,
                            g.clock + c[0]);
    }
  }
  {
    PROFILE("chunks: draw");
    drawChunks();
  }
  glDisable(GL_TEXTURE_2D);
  if (!under) {
    PROFILE("airships");
    skyTraffic(g, p, g.clock);
  }
  glFogf(GL_FOG_START, under ? 0 : 14 - 9 * rain);
  glFogf(GL_FOG_END, under ? 9 : (chase ? 95 : 62) - 28 * rain);
  {
    PROFILE("wildlife");
    wildlife(g, p, g.clock);
  }
  if (w.cities) {
    PROFILE("tanks");
    armour(g, p, g.clock);
  }
  if (w.rivers) {
    PROFILE("river");
    riverSurface(w, p, g.clock);
  }
  {
    PROFILE("sea");
    seaSurface(w, p, g.clock);
  }
  {
    PROFILE("water blocks");
    drawWater();
  }
  glDisable(GL_LIGHTING);
  glDisable(GL_LIGHT0);
  for (int i = 0; i < Atmosphere::fireLights; ++i)
    glDisable(GL_LIGHT1 + i);
  glDisable(GL_COLOR_MATERIAL);
  {
    PROFILE("machines + wires");
    machinery(g, p);
    wires(w, p, g.clock, tool == Tool::Wiring && p.hasTool(tool));
  }
  for (auto &[name, b] : g.people)
    if (!b.inTank && (name != id || external || chase))
      survivor(name, b, g.clock, name == id ? tool : Tool::None, name == id,
               b.aboard >= 0 ? w.ships[b.aboard].yaw : 0);
  {
    PROFILE("particles");
    updateParticles(g, eye);
    drawParticles();
  }
  if (!reduced && rain && !under && !w.sheltered(p.feet()))
    rainLines(eye, g.clock, rain, snow);
  glDisable(GL_FOG);
  if (!p.operatingTurret() && !titleView && p.station < 0 && !external &&
      !front && !tank) {
    Player view = p; // drawn in camera space: give it the world look
    view.in.yaw = yaw;
    arcadeView(view, g.clock, tool); // what you hold, in first person
  }
  Cell hit{}, q;
  PROFILE("target + hud");
  bool found = !p.operatingTurret() && !front && p.aboard < 0 && !p.inTank &&
               p.target(w, hit, q,
                        tool == Tool::Spear               ? SpearRange
                        : tool == Tool::Wiring            ? 9
                        : isPick(tool) || isHatchet(tool) ? 5
                        : frontGun(tool)                  ? gunRange(tool)
                        : isSword(tool)                   ? 3.5
                        : tool != Tool::None || titleView ? 32
                                                          : 5);
  if (found && !isNatural(w.get(hit)) && w.get(hit) != Log &&
      w.get(hit) != PineLeaves && w.get(hit) < Sprout) {
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    box(hit[0] - .004, hit[1] - .004, hit[2] - .004, 1.008, 1.008, 0xffdb89);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
  }

  finishRetro(width, height); // stretch it over the window, dithered

  // ---- 2D overlay ----------------------------------------------------------
  glDisable(GL_DEPTH_TEST);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0, width, height, 0, -1, 1);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  if (panel)
    panel->draw(width, height);
  else
    drawHud({g,
             p,
             width,
             height,
             view.help,
             view.minimap,
             view.menu,
             view.bar,
             view.drag,
             view.atBench,
             tool,
             titleView,
             front,
             front && !external,
             eye,
             yaw,
             pitch,
             chase,
             region,
             snow,
             rain,
             found,
             hit,
             view.robotPage,
             view.robotRow,
             view.avatar,
             view.speedShown});
  glDisable(GL_BLEND);
}
