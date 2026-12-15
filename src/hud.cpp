// ===========================================================================
//  hud.cpp  —  the 2D overlay: meters, hotbar, hints, inventory, wiring panel
// ===========================================================================
//  Drawn after the 3D scene with an orthographic projection in which one
//  unit is one pixel and (0, 0) is the top-left corner of the window.
#include "render_parts.hpp"
#include <SDL3/SDL_timer.h>
using namespace std;

static string machineInfo(const Machine &m) {
  string s = blockNames[m.type];
  s += m.active == 0 ? " / OFF" : m.active == 1 ? " / RUN" : " / GRID";
  if ((m.type >= Door && m.type <= Bench) || m.type == Campfire)
    return blockNames[m.type];
  if (!m.sources.empty() && !m.enabled && m.type != Lamp && m.type != Logic)
    return string(blockNames[m.type]) + " / PAUSED BY WIRE";
  if (m.type == Lamp)
    return m.active ? "LAMP ON" : "LAMP OFF";
  if (m.type == Slab || m.type == Ramp)
    return blockNames[m.type];
  if (m.type == Wind || m.type == Solar)
    s += " / " + to_string(m.charge) + " POWER";
  if (m.type == Tank)
    s += " / " + to_string(m.charge) + " WATER";
  if (m.type == Logic)
    s += " / " + string(array{"AND", "OR", "NOT"}[m.dir % 3]);
  if (m.type == Sequencer) {
    s += " / ";
    for (int i = 0; i < 4; i++)
      s += m.charge & (1 << i) ? "1" : "0";
    s += " / STEP " + to_string(m.dir + 1);
  }
  if (m.type == Generator)
    s += " / LOG " + to_string(m.input);
  if (m.type == Battery || m.type == Generator)
    s += " / " + to_string(m.charge) + " POWER";
  if (m.type == Belt)
    s += " / " + string(array{"NORTH", "EAST", "SOUTH", "WEST"}[m.dir]);
  if (m.type == Furnace || m.type == Press)
    s += " / IN " + to_string(m.input);
  if (m.stock)
    s += " / " + to_string(m.stock) + " " + blockNames[m.item];
  return s;
}
static void deviceTags(World &w, const Player &p, int cx, int cy) {
  if (cx < 440 || cy < 265)
    return;
  const double cs = cos(p.in.yaw), sn = sin(p.in.yaw), cp = cos(p.in.pitch),
               sp = sin(p.in.pitch);
  for (const auto &[loc, m] : w.machines) {
    if (!hasOutputPin(m.type) && !hasInputPin(m.type))
      continue;
    double x = loc[0] + .5 - p.x, y = loc[1] + 1.36 - p.y - 1.6,
           z = loc[2] + .5 - p.z;
    double flat = x * sn - z * cs, depth = flat * cp + y * sp;
    if (depth < 1 || hypot(hypot(x, z), y) > 9.2)
      continue;
    double scale = cy * .09 / (.065 * depth);
    int u = cx + scale * (x * cs + z * sn),
        v = cy - scale * (y * cp - flat * sp);
    if (u < 75 || u > 2 * cx - 75 || v < 34 || v > 2 * cy - 165 ||
        (u < 330 && v < 205))
      continue;
    string text = blockNames[m.type];
    if (m.type == Logic)
      text = array{"AND", "OR", "NOT"}[m.dir % 3];
    if (m.type == Switch || m.type == Lamp)
      text += m.active ? " ON" : " OFF";
    int left = u - int(text.size()) * 6;
    rect(left - 7, v - 23, 14 + text.size() * 12, 23, 0x0b171a, .92);
    label(left, v - 18, text, m.active ? 0x85f3c7 : 0xffdfa2);
    if (m.type == Logic) {
      for (int idx : {0, 1}) {
        auto pin = socketPoint(loc, false, idx);
        double a = pin[0] - p.x, b = pin[1] - p.y - 1.6, c = pin[2] - p.z;
        double f = a * sn - c * cs, D = f * cp + b * sp;
        if (D < .3)
          continue;
        int sx = cx + cy * .09 / .065 * (a * cs + c * sn) / D,
            sy = cy - cy * .09 / .065 * (b * cp - f * sp) / D;
        rect(sx - 27, sy - 10, 18, 19, 0x112127);
        label(sx - 23, sy - 8, idx ? "B" : "A", idx ? 0xff9966 : 0xffca4c);
      }
    } else if (hasInputPin(m.type)) {
      rect(u - 34, v, 34, 14, 0x183135, .96);
      label(u - 23, v + 3, "IN", 0xffba57, 1);
    }
    if (hasOutputPin(m.type)) {
      rect(u, v, 34, 14, 0x183135, .96);
      label(u + 8, v + 3, "OUT", 0x64edfa, 1);
    }
  }
}

static void wirePanel(World &w, const Player &p, int cx, int cy, int height,
                      Cell hit, bool found) {
  constexpr int black = 0x0c191d, cyan = 0x60e2ec, gold = 0xffb655,
                white = 0xfff4de;
  int y = height - 105;
  rect(cx - 308, y, 616, 88, black, .96);
  bool pending = p.lead[1] >= 0;
  label(cx - 290, y + 11,
        pending ? "2  CLICK INPUT A OR B  /  CENTER AUTO"
                : "1  CLICK SOURCE   /   CYAN OUT",
        pending ? gold : cyan);
  label(cx - 290, y + 36,
        pending ? "RMB CANCEL   /   L EXIT" : "RMB REMOVE INPUT   /   L EXIT",
        white);
  static const char *notes[] = {"E SWITCH   Q GATE   /   SIGNAL ONLY",
                                "AIM AT A DEVICE WITHIN 9 BLOCKS",
                                "NO INPUT WIRES HERE",
                                "LAST WIRE REMOVED",
                                "CHOOSE A SWITCH / TIMER / GATE",
                                "CHOOSE A GATE / LAMP / MACHINE",
                                "INPUT FULL / RMB CANCEL THEN REMOVE",
                                "TOO FAR / LIMIT 16 BLOCKS",
                                "ALREADY CONNECTED",
                                "FEEDBACK LOOP BLOCKED",
                                "CONNECTED / E TOGGLE SWITCH"};
  label(cx - 290, y + 61, notes[clamp(p.feedback, 0, 10)],
        p.feedback == 10 ? cyan : gold);
  if (found && w.machines.contains(hit)) {
    auto &m = w.machines.at(hit);
    string line = machineInfo(m);
    if (m.type == Logic) {
      for (int idx : {0, 1}) {
        string state = "--";
        for (int k = 0; k < int(m.sources.size()); k++)
          if (m.pin(k) == idx && w.machines.contains(m.sources[k]))
            state = w.machines.at(m.sources[k]).active ? "ON" : "OFF";
        line += string(idx ? " / B " : " / A ") + state;
      }
    } else if (hasInputPin(m.type))
      line += " / IN " + to_string(m.sources.size()) + "/" +
              to_string(m.type == Logic ? 2 : 1);
    int l = int(line.size()) * 6;
    rect(cx - l - 10, y - 37, l * 2 + 20, 30, black, .95);
    label(cx - l, y - 29, line, white);
  }
}

const vector<BuildPage> &buildCatalog() {
  static const vector<BuildPage> pages{
      {"BUILD",
       {Cobble, StoneBrick, Timber, Thatch, Plaster, Ramp, Slab, Door, Window}},
      {"CAMP", {Campfire, Bench, Crate, Pipe, Tank}},
      {"FACTORY",
       {Generator, Cable, Battery, Drill, Furnace, Belt, Press, Shipyard}},
      {"POWER", {Solar, Wind, Switch, Logic, Sequencer, Lamp}}};
  return pages;
}

// A small coloured square standing for block `b`.
static int swatch(int b) {
  if (b == Ingot)
    return 0xdad1bb;
  if (b == Plate)
    return 0x829aa5;
  if (b <= Sand)
    return palette[b];
  if (b >= Generator && finishes[b - Generator])
    return finishes[b - Generator];
  switch (b) {
  case Coal:
    return 0x2b2a2c;
  case Copper:
    return 0xc9773d;
  case Cobble:
    return 0x8c8a84;
  case StoneBrick:
    return 0xa5a39b;
  case Timber:
    return 0x4e3425;
  case Thatch:
    return 0xd2b062;
  case Plaster:
    return 0xe6ded0;
  case Sticks:
    return 0x83603a;
  default:
    return 0x6f6d68;
  }
}

// The inventory: what you carry on the left, what you can build on the
// right (one tab at a time), and details of the highlighted entry below.
static void inventory(const Player &p, int selected, int width, int height) {
  const int ink = 0x0d1719, dim = 0x7d908d, cream = 0xf6efd9, gold = 0xffb64e,
            green = 0x89d6ab;
  rect(0, 0, width, height, 0x050b0d, .55);
  float scale = min({1.f, width / 860.f, height / 470.f});
  glPushMatrix();
  glTranslatef(width / 2.f - 410 * scale, height / 2.f - 210 * scale, 0);
  glScalef(scale, scale, 1);
  rect(0, 0, 820, 420, ink, .97);
  rect(0, 0, 820, 4, gold);
  label(24, 22, "INVENTORY", cream, 3);
  label(690, 26, "I  CLOSE", dim);

  // Carried items: only the ones we have, four to a row.
  label(24, 74, "PACK", gold);
  int n = 0;
  for (int b = 1; b < Count; b++) {
    if (!p.bag[b])
      continue;
    int x = 24 + (n % 2) * 128, y = 98 + (n / 2) * 40;
    rect(x, y, 30, 30, swatch(b));
    label(x + 36, y + 2, to_string(p.bag[b]), cream);
    label(x + 36, y + 17, string(blockNames[b]).substr(0, 7), dim);
    n++;
  }
  if (!n)
    label(24, 100, "EMPTY", dim);
  label(24, 368,
        "FOOD " + to_string(p.berries + p.meat + p.meals) + "   WATER " +
            to_string(p.flask) + "/3",
        green);

  // Build tabs.
  auto &pages = buildCatalog();
  int page = 0;
  for (int i = 0; i < int(pages.size()); i++)
    if (ranges::count(pages[i].items, selected))
      page = i;
  rect(286, 66, 1, 320, 0x34494b);
  for (int i = 0; i < int(pages.size()); i++) {
    int x = 308 + i * 124;
    if (i == page)
      rect(x - 8, 68, 112, 24, 0x34423d);
    label(x, 74, pages[i].name, i == page ? gold : dim);
  }
  auto &items = pages[page].items;
  for (int i = 0; i < int(items.size()); i++) {
    int b = items[i], y = 106 + 26 * i;
    bool can = p.creative || p.affordable(b) || p.bag[b] > 0;
    if (b == selected) {
      rect(300, y - 6, 500, 24, 0x34423d);
      rect(300, y - 6, 3, 24, gold);
    }
    rect(312, y - 1, 13, 13, swatch(b));
    label(336, y, blockNames[b], b == selected ? gold : can ? cream : dim);
    label(540, y, p.bag[b] ? "HAVE " + to_string(p.bag[b]) : cost(b),
          can ? green : dim);
  }
  label(308, 346, recipes[selected - Generator].description, gold);
  label(308, 372, "ARROWS CHOOSE   ENTER HOLD   RMB PLACE", cream);
  glPopMatrix();
}

// --- Status icons
// ------------------------------------------------------------- Little
// pixel-art pictures, one string per row: '#' is the main colour,
// '+' a highlight, 'b' bone, '.' empty. Each pixel is drawn 3x3.
const char *heartIcon[] = {".##.##.", "#+#####", "#######",
                           ".#####.", "..###..", "...#..."};
const char *foodIcon[] = {"...###.", "..#+###", "..#####", "..####.",
                          ".b###..", "b.b....", ".b....."};
const char *waterIcon[] = {"...#...", "..###..", "..#+#..", ".##+##.",
                           ".#####.", ".#####.", "..###.."};
constexpr int IconPixel = 3, IconSize = 7 * IconPixel;

// Draw one icon at (x, y), filled `fill` of the way (0, .5 or 1) from the
// left; the rest is drawn in `empty`. A dark outline goes round it all.
template <size_t Rows>
static void icon(const char *(&rows)[Rows], int x, int y, double fill, int full,
                 int empty) {
  for (int pass : {0, 1}) // 0: outline, 1: colour
    for (size_t r = 0; r < Rows; r++)
      for (int c = 0; rows[r][c]; c++) {
        char ch = rows[r][c];
        if (ch == '.')
          continue;
        int px = x + c * IconPixel, py = y + r * IconPixel;
        if (pass == 0) {
          rect(px - 1, py - 1, IconPixel + 2, IconPixel + 2, 0x0b0f10, .85);
          continue;
        }
        bool lit = c < fill * 7 + .01;
        int tint = !lit ? empty : ch == 'b' ? 0xeee3cf : full;
        if (ch == '+' && lit)
          tint = 0xffffff;
        rect(px, py, IconPixel, IconPixel, tint);
      }
}

// A row of ten icons for a 0..100 stat: each icon is 10 points. Rows on
// the right of the hotbar fill from right to left, as in Minecraft.
template <size_t Rows>
static void statRow(const char *(&rows)[Rows], int x, int y, double value,
                    int full, int empty, bool fromRight, double shake) {
  for (int i = 0; i < 10; i++) {
    double left = value - i * 10, fill = left >= 9.5 ? 1 : left >= 4.5 ? .5 : 0;
    int slot = fromRight ? 9 - i : i;
    // Low stats shake, so they catch your eye.
    int dy = shake > 0 ? int(round(2 * sin(shake * 13 + i * 1.7))) : 0;
    if (fromRight && fill == .5) { // a half icon is filled on its right
      icon(rows, x + slot * (IconSize + 3), y + dy, 1, empty, empty);
      for (size_t r = 0; r < Rows; r++)
        for (int c = 4; rows[r][c]; c++)
          if (rows[r][c] != '.')
            rect(x + slot * (IconSize + 3) + c * IconPixel,
                 y + dy + r * IconPixel, IconPixel, IconPixel,
                 rows[r][c] == 'b' ? 0xeee3cf : full);
      continue;
    }
    icon(rows, x + slot * (IconSize + 3), y + dy, fill, full, empty);
  }
}

// A block drawn as a little cube seen from above, its texture on the top
// and two sides (the sides darker, as if lit from above). (cx, cy) is the
// centre of the picture and `size` its half-height.
static void blockIcon(int b, float cx, float cy, float size, float bright) {
  GLuint texture = blockTexture(b);
  if (!texture) { // no texture: a plain square of the item's colour
    rect(cx - size * .7f, cy - size * .7f, size * 1.4f, size * 1.4f, swatch(b));
    return;
  }
  float s = size, w = size * .87f; // half-width of a cube seen this way
  struct Face {
    float shade, corner[4][2];
  } faces[] = {
      {1.f,
       {{cx, cy - s}, {cx + w, cy - s / 2}, {cx, cy}, {cx - w, cy - s / 2}}},
      {.78f,
       {{cx - w, cy - s / 2}, {cx, cy}, {cx, cy + s}, {cx - w, cy + s / 2}}},
      {.6f,
       {{cx, cy}, {cx + w, cy - s / 2}, {cx + w, cy + s / 2}, {cx, cy + s}}},
  };
  const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, texture);
  glBegin(GL_QUADS);
  for (auto &f : faces) {
    glColor4f(f.shade * bright, f.shade * bright, f.shade * bright, 1);
    for (int k = 0; k < 4; k++) {
      glTexCoord2fv(uv[k]);
      glVertex2fv(f.corner[k]);
    }
  }
  glEnd();
  glDisable(GL_TEXTURE_2D);
}

// Text with a 1-pixel dark shadow, readable over any picture.
static void shadowed(int x, int y, const string &text, int c, int s = 2) {
  label(x + s / 2 + 1, y + s / 2 + 1, text, 0x0b0f10, s);
  label(x, y, text, c, s);
}

void drawHud(const HudView &v) {
  // Unpack the view so the code below can use short local names.
  Game &g = v.g;
  World &w = g.w;
  const Player &p = v.player, &eye = v.eye;
  const int width = v.width, height = v.height, menu = v.menu;
  const bool help = v.help, minimap = v.minimap, titleView = v.titleView,
             chase = v.chase, snow = v.snow, found = v.found;
  const double yaw = v.yaw, pitch = v.pitch, rain = v.rain;
  const string &region = v.region;
  const Tool tool = v.tool;
  const Cell hit = v.hit;
  int cx = width / 2, cy = height / 2, ink = 0x111b1d, cream = 0xfff4d8,
      gold = 0xffb64e;
  if (p.helm >= 0) {
    auto &s = w.ships[p.helm];
    // Project the simulated terrain selection through either camera.
    if (p.creative && !menu) {
      Cell contact;
      if (p.fluxContact(w, contact)) {
        double x = contact[0] + .5 - eye.x, y = contact[1] + .5 - eye.y - 1.6,
               z = contact[2] + .5 - eye.z;
        double f = x * sin(yaw) - z * cos(yaw),
               depth = f * cos(pitch) + y * sin(pitch);
        if (depth > .1) {
          double scale = height * .045 / (.065 * depth);
          int u = cx + scale * (x * cos(yaw) + z * sin(yaw)),
              v = cy - scale * (y * cos(pitch) - f * sin(pitch));
          for (int d : {-1, 1}) {
            rect(u - 5, v + 9 * d, 11, 2, 0x52ffdc);
            rect(u + 9 * d, v - 5, 2, 11, 0x52ffdc);
          }
        }
      }
    }
    auto bearing = [](double a) {
      int deg = (int(round(a * 57.29578)) % 360 + 360) % 360;
      return to_string(deg + 1000).substr(1);
    };
    // Riveted windscreen frame with separate course and view bearings.
    if (!chase)
      for (int x : {0, width - 18}) {
        rect(x, 0, 18, height, 0x302f29);
        rect(x + 4, 0, 10, height, 0x5b5141);
        for (int j = 23; j < height; j += 58)
          rect(x + 7, j, 4, 4, 0xb8a57e);
      }
    if (!chase)
      rect(0, 0, width, 8, 0x3b392e);
    rect(cx - 197, 8, 394, 46, ink, .93);
    label(cx - 181, 23,
          "HELM 0" + to_string(p.helm + 1) + "  HDG " + bearing(s.yaw) +
              "  LOOK " + bearing(s.yaw + p.in.yaw),
          gold);
    rect(0, height - 90, width, 90, ink, .94);
    rect(0, height - 94, width, 4, 0xb59259);
    label(34, height - 76,
          "X " + to_string(int(floor(s.x))) + "   Z " +
              to_string(int(floor(s.z))) + "   ALT " + to_string(int(s.y)) +
              "   HP " + to_string(int(p.health)) + "   " + region,
          0x87e4ca);
    label(34, height - 51,
          "W/S DRIVE   A/D TURN   SPACE/CTRL LIFT   MOUSE LOOK", cream);
    string status = chase ? "F1 COCKPIT  F4 EXIT" : "F1 CHASE  F4 EXIT";
    if (p.creative)
      status += "  LMB FLUX CANNON";
    if (w.raids)
      status += w.dropDelay
                    ? "    RECHARGE " + to_string((w.dropDelay + 59) / 60)
                    : "    F6 DROP";
    label(34, height - 26, status, gold);
    if (menu)
      inventory(p, menu, width, height);
    return;
  }
  int dock = p.nearbyShip(w);
  if (dock >= 0 && tool == Tool::None && !titleView && !menu &&
      (width > 840 || !help)) {
    bool busy = any_of(g.people.begin(), g.people.end(),
                       [&](auto &kv) { return kv.second.helm == dock; });
    rect(cx - 136, 18, 272, 32, ink, .92);
    label(cx - 124, 27,
          (busy ? "AIRSHIP IN USE  0" : "F4 BOARD AIRSHIP 0") +
              to_string(dock + 1),
          gold);
  }
  if (tool == Tool::Wiring) {
    rect(20, 20, 236, 160, ink, 1);
    label(36, 35, "WIRING", cream, 3);
    label(36, 73, "OUT   CYAN", 0x60e2ec);
    label(36, 101, "IN    AMBER", gold);
    label(36, 133, "LIVE  GREEN", 0x54ebb6);
    rect(cx - 10, cy - 1, 20, 2, cream);
    rect(cx - 1, cy - 10, 2, 20, cream);
    deviceTags(w, p, cx, cy);
    wirePanel(w, p, cx, cy, height, hit, found);
    return;
  }
  // Top left: where and when. Everything else is at the bottom, or in
  // the H field guide.
  const int compact = height < 550;
  {
    int min = (720 + g.clock / 50) % 1440;
    auto num = [](int v) { return (v < 10 ? "0" : "") + to_string(v); };
    auto [x, y, z] = p.feet();
    rect(20, 20, 220, 74, ink, .8);
    rect(20, 20, 4, 74, gold);
    label(34, 29,
          num(min / 60) + "." + num(min % 60) + "  " +
              (snow && rain > .06 ? "SNOW" : weatherName(g.clock)),
          cream);
    label(34, 52, region, 0xa6efd8);
    label(34, 75,
          to_string(x) + " / " + to_string(y) + " / " + to_string(z) +
              (p.creative ? "   CREATIVE" : ""),
          p.creative ? 0x76eaca : 0x9aa7a2, 1);
  }

  // Bottom: hearts (health) on the left over the hotbar, food on the
  // right with water above it, and a stamina bar while it is not full.
  const int barLeft = cx - 252, barRight = cx + 249, barTop = height - 92;
  const int rowWidth = 10 * IconSize + 9 * 3;
  double shake = g.clock / 60.;
  statRow(heartIcon, barLeft, barTop - 30, p.health, 0xe8402f, 0x3a2423, false,
          p.health < 25 ? shake : 0);
  statRow(foodIcon, barRight - rowWidth, barTop - 30, p.food, 0xb8743a,
          0x3a3026, true, p.food < 20 ? shake : 0);
  statRow(waterIcon, barRight - rowWidth, barTop - 56, p.water, 0x4fb4e8,
          0x243238, true, p.water < 20 ? shake : 0);
  if (p.energy < 99.5) {
    rect(barLeft, barTop - 6, 501, 4, 0x1c2526, .9);
    rect(barLeft, barTop - 6, 501 * clamp(p.energy, 0., 100.) / 100, 4,
         p.energy < 15 ? 0xff7a4a : 0x9ad36e);
  }
  // Supplies beside the hotbar.
  {
    int l = barRight + 14, t = barTop + 4;
    vector<pair<string, int>> supplies{
        {"F BERRY " + to_string(p.berries), 0xff9773},
        {"R FLASK " + to_string(p.flask) + "/3", 0x82def0},
        {"G SEEDS " + to_string(p.seeds), 0xc7dd85}};
    if (p.meat)
      supplies.push_back({"Y COOK " + to_string(p.meat) + " MEAT", gold});
    if (p.meals)
      supplies.push_back({"U EAT " + to_string(p.meals) + " MEAL", gold});
    rect(l - 6, t - 6, 140, 4 + 21 * supplies.size() - 1, ink, .8);
    for (auto &[text, tint] : supplies) {
      label(l, t, text, tint);
      t += 21;
    }
  }
  int strip = barTop - 64;
  string warning = p.notice       ? "RESPAWNED / HALF SUPPLIES LOST"
                   : p.water < 20 ? "LOW WATER / FIND BLUE PUMP"
                   : p.food < 20  ? "LOW FOOD / FIND RED BERRIES"
                   : p.energy < 2 ? "EXHAUSTED / REST"
                                  : "";
  if (!warning.empty()) {
    int half = warning.size() * 6;
    rect(cx - half - 10, strip - 35, 2 * half + 20, 27, ink, .9);
    label(cx - half, strip - 28, warning, 0xff986f);
  }
  rect(cx - 9, cy - 1, 18, 2, cream);
  rect(cx - 1, cy - 9, 2, 18, cream);
  Animal animal;
  if (tool == Tool::Knife && p.findAnimal(w, 3, animal)) {
    rect(cx - 138, cy + 22, 276, 28, ink, .92);
    label(cx - 124, cy + 29, animal.dead ? "LMB HARVEST MEAT" : "LMB HUNT",
          cream);
  } else if (found) {
    int type = w.get(hit);
    string n = blockNames[type];
    if (type == Pump)
      n = "E  DRINK + REFILL";
    if (type == Berry)
      n = "E  HARVEST BERRIES";
    if (type == Grass || type == Soil)
      n = p.creative     ? "G  PLANT / P  PUMP"
          : p.seeds == 0 ? "NEED SEEDS / P PUMP"
          : p.flask == 0 ? "NEED WATER / P PUMP"
                         : "G  PLANT / P  PUMP";
    if (isMachine(type)) {
      n = machineInfo(w.machines.at(hit));
      string hints = type == Door        ? "E OPEN/CLOSE Q ROTATE"
                     : type == Window    ? "Q ROTATE"
                     : type == Bench     ? "E REST  Q ROTATE"
                     : type == Switch    ? "E TOGGLE"
                     : type == Logic     ? "Q CHANGE GATE"
                     : type == Sequencer ? "Q STEP  E TOGGLE BIT"
                     : type == Tank      ? "E REFILL"
                     : type == Ramp      ? "Q ROTATE"
                     : type == Campfire  ? "E ADD FUEL  Y COOK"
                     : type == Shipyard  ? "E LOAD PLATE"
                     : type >= Solar     ? "LMB DISMANTLE"
                     : type == Belt      ? "Q TURN  T TAKE"
                     : type == Generator ? "E ADD LOG  T TAKE"
                     : type == Crate     ? "E LOAD SELECTED  T TAKE"
                     : type == Press     ? "E LOAD INGOT  T TAKE"
                     : type == Furnace   ? "E LOAD ORE  T TAKE"
                                         : "T TAKE  LMB DISMANTLE";
      rect(cx - 160, cy + 49, 320, 27, ink, .9);
      label(cx - int(hints.size()) * 6, cy + 55, hints, gold);
      const auto &device = w.machines.at(hit);
      if (!compact && type == Sequencer) {
        rect(cx - 160, cy + 76, 320, 34, ink, .9);
        for (int i = 0; i < 4; i++) {
          int l = cx - 148 + i * 75;
          rect(l, cy + 82, 70, 14,
               device.charge & (1 << i) ? 0x72d0b1 : 0x46555a);
          if (device.dir == i)
            rect(l, cy + 98, 70, 3, gold);
          if (i == g.clock / 60 % 4)
            rect(l + 31, cy + 85, 8, 8, cream);
        }
      } else if (!compact &&
                 (type == Tank || type == Battery || type == Generator ||
                  type == Crate || type == Furnace || type == Press)) {
        int cap = type == Tank        ? 24
                  : type == Battery   ? 120
                  : type == Generator ? 60
                  : type == Crate     ? 64
                                      : 16;
        int value = type == Tank || type == Battery || type == Generator
                        ? device.charge
                        : device.stock;
        rect(cx - 160, cy + 76, 320, 14, ink, .95);
        rect(cx - 152, cy + 78, 304, 6, 0x3d5054);
        rect(cx - 152, cy + 78, 304 * value / cap, 6,
             type == Tank ? 0x69cee3 : 0x78d6a9);
      }
    }
    int half = 6 * n.size();
    rect(cx - half - 9, cy + 22, half * 2 + 18, 26, ink, .85);
    label(cx - half, cy + 28, n, cream);
  }
  for (int i = 1; i <= 7; i++) {
    int b = i == 7 ? Sand : i;
    int l = cx - 252 + (i - 1) * 72, t = height - 92;
    bool active = p.in.slot == b;
    rect(l, t, 69, 70, ink, .85);
    if (active) { // a bright frame round the selected slot
      rect(l - 2, t - 2, 73, 3, gold);
      rect(l - 2, t + 69, 73, 3, gold);
      rect(l - 2, t, 3, 70, gold);
      rect(l + 68, t, 3, 70, gold);
    }
    // Just the picture and how many: empty slots are dimmed, no number.
    int have = p.creative ? 1 : p.bag[b];
    blockIcon(b, l + 34.5f, t + 33, 21, have ? 1 : .35f);
    if (!p.creative && have) {
      string n = to_string(have);
      shadowed(l + 64 - 12 * int(n.size()), t + 50, n, cream);
    }
  }
  // When you pick another slot, its name shows above the hotbar for a
  // moment and then goes away.
  {
    static int shownSlot = -1;
    static Uint64 changedAt = 0;
    Uint64 now = SDL_GetTicks();
    if (p.in.slot != shownSlot) {
      shownSlot = p.in.slot;
      changedAt = now;
    }
    if (now - changedAt < 1500 && tool == Tool::None && p.in.slot > 0 &&
        p.in.slot < Count) {
      string n = blockNames[p.in.slot];
      int half = 6 * n.size();
      rect(cx - half - 8, barTop - 92, 2 * half + 16, 24, ink, .75);
      label(cx - half, barTop - 87, n, cream);
    }
  }
  if (tool != Tool::None) {
    rect(cx - 155, strip - 36, 310, 28, ink, .91);
    label(cx - 139, strip - 29,
          tool == Tool::Knife         ? "FIELD KNIFE / 1-7 EXIT"
          : tool == Tool::CometRocket ? "COMET ROCKET"
          : tool == Tool::EmberRocket ? "EMBER ROCKET"
          : tool == Tool::Pulse       ? "PULSE / 1-7 UNEQUIP"
          : tool == Tool::Nova        ? "NOVA / 1-7 UNEQUIP"
                                      : "BLAST ORB / 1-7 UNEQUIP",
          gold);
  } else if (isMachine(p.in.slot) || p.in.slot >= Ingot) {
    string n = blockNames[p.in.slot];
    if (isMachine(p.in.slot) && p.creative)
      n += " / RMB BUILD FREE";
    else if (isMachine(p.in.slot))
      n += (p.affordable(p.in.slot) ? " / RMB BUILD / " : " / NEED / ") +
           cost(p.in.slot);
    else
      n += " / " + to_string(p.bag[p.in.slot]) + " / E STORE";
    int half = 6 * n.size();
    rect(cx - half - 10, strip - 35, half * 2 + 20, 28, ink, .95);
    label(cx - half, strip - 28, n, gold);
  }
  // The map sits in the top-right corner; the field guide goes under it.
  const int mapSize = compact ? 120 : 180;
  int guideTop = 20;
  if (minimap && !titleView) {
    drawMinimap(g, p, yaw, width - mapSize - 24, 24, mapSize);
    guideTop += mapSize + 16;
  }
  if (help) {
    int l = width - 310;
    rect(l, guideTop, 290, compact ? 166 : 279, ink, .86);
    label(l + 14, guideTop + 14, "FIELD GUIDE     H HIDE", gold);
    int t = guideTop + (compact ? 34 : 42);
    for (auto line :
         {"WASD MOVE  SPACE JUMP", "LMB MINE   RMB BUILD",
          "1-7 SELECT  ESC MENU", "I INVENTORY  L WIRING", "SHIFT SPRINT",
          "E  HARVEST OR REFILL", "G  SEED + WATER", "K KNIFE  Y COOK",
          p.creative        ? "F2 SURVIVAL  Z X V 0"
          : w.allowCreative ? "F2 CREATIVE  U MEAL"
                            : "U EAT MEAL",
          "C 1 LOG / 4 PLANK", "O MAP  F7 VIEW"}) {
      label(l + 14, t, line, cream, compact ? 1 : 2);
      t += compact ? 11 : 21;
    }
  }
  if (help && height > 480) {
    int top = guideTop + (compact ? 169 : 282);
    rect(width - 310, top, 290, 76, ink, .89);
    label(width - 296, top + 7, "AIRSHIPS   X / Z", gold);
    for (int i = 0; i < int(w.ships.size()); ++i) {
      auto &s = w.ships[i];
      label(width - 296, top + 29 + i * 21,
            "0" + to_string(i + 1) + "  " +
                (s.built ? to_string(int(floor(s.x))) + " / " +
                               to_string(int(floor(s.z)))
                         : "NOT BUILT"),
            s.built ? cream : 0x7d908d);
    }
  }
  if (w.swimming(p.x, p.y, p.z)) {
    rect(cx - 142, 18, 284, 30, ink, .86);
    label(cx - 125, 26, "SPACE SURFACE / CTRL", 0x89ddf2);
  }
  if (menu)
    inventory(p, menu, width, height);
}
