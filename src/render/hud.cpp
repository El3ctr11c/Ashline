// ===========================================================================
//  hud.cpp  —  the 2D overlay: meters, hotbar, hints, inventory, wiring panel
// ===========================================================================
//  Drawn after the 3D scene with an orthographic projection in which one
//  unit is one pixel and (0, 0) is the top-left corner of the window.
#include "render/render_parts.hpp"
#include "sim/airship.hpp"
#include "sim/tank.hpp"
#include <SDL3/SDL_timer.h>
using namespace std;

static string machineInfo(const Machine &m) {
  if (m.type == GunTurret)
    return "GUN TURRET";
  if (m.type == Torch)
    return "TORCH";
  if (m.type == Forge)
    return "FORGE / ORE " + to_string(m.input) + " / HEAT " +
           to_string(m.charge) + " / OUT " + to_string(m.stock);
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
  int y = height - 208;
  rect(cx - 308, y, 616, 88, black, .96);
  bool pending = p.lead[1] >= 0;
  label(cx - 290, y + 11,
        pending ? "2  CLICK INPUT A OR B  /  CENTER AUTO"
                : "1  CLICK SOURCE   /   CYAN OUT",
        pending ? gold : cyan);
  label(cx - 290, y + 36,
        pending ? "RMB CANCEL   /   CHANGE SLOT TO EXIT"
                : "RMB REMOVE INPUT   /   CHANGE SLOT TO EXIT",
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
  case Concrete:
    return 0x9a9892;
  case Asphalt:
    return 0x3a3b3d;
  case CharredLog:
    return 0x2a2522;
  case Sandbag:
    return 0x9c8a62;
  case BarbedWire:
    return 0x6b6c6e;
  case TankTrap:
    return 0x4a4d50;
  case Sticks:
    return 0x83603a;
  default:
    return 0x6f6d68;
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

// Icons share the block textures and the colours of the held tools.
static void itemIcon(const Player &p, int id, int x, int y) {
  int n = quantity(p, id);
  if (id == GunTurret) {
    rect(x - 20, y + 11, 40, 7, 0x595f4c);
    rect(x - 9, y - 3, 18, 15, 0xb38951);
    rect(x - 24, y - 12, 28, 6, 0xc69549);
    rect(x - 11, y - 16, 27, 16, 0x777e56);
    rect(x - 6, y - 11, 9, 4, 0x83d8c5);
    return;
  }
  if (id == Electronics) {
    rect(x - 18, y - 15, 36, 28, 0x23877b);
    for (int i = -2; i <= 2; i++)
      rect(x + 6 * i - 2, y + 10, 4, 7, 0xffcc66);
    for (int i : {-1, 1})
      rect(x + 12 * i - 2, y - 10, 4, 14, 0x82ead0);
    rect(x - 8, y - 10, 16, 16, 0x203547);
    rect(x - 5, y - 7, 4, 4, 0xd4ffff);
    return;
  }
  if (id == Scrap) {
    rect(x - 19, y - 3, 38, 16, 0x94472f);
    rect(x - 17, y - 2, 34, 3, 0xce8253);
    glPushMatrix();
    glTranslated(x, y, 0);
    glRotated(-35, 0, 0, 1);
    rect(-20, -10, 40, 11, 0x7b878a);
    rect(-20, -10, 40, 3, 0xcccfbc);
    for (int i : {-13, 13})
      rect(i - 2, -6, 4, 4, 0x33363b);
    glPopMatrix();
    return;
  }
  if (id == Torch) {
    rect(x - 3, y - 7, 6, 27, 0x99542f);
    rect(x - 7, y - 12, 14, 10, 0x492e21);
    rect(x - 6, y - 20, 12, 12, 0xf57325);
    rect(x - 3, y - 24, 6, 14, 0xffdc68);
    return;
  }
  if (id == Bench) {
    for (int side : {-1, 1})
      rect(x + side * 14 - 3, y - 3, 6, 20, 0x9c6437);
    rect(x - 20, y - 8, 40, 8, 0xdfa15c);
    rect(x - 13, y - 12, 15, 6, 0x75b5ce);
    rect(x + 6, y - 16, 9, 8, 0xb6bec1);
    return;
  }
  if (id == Forge || id == Furnace) {
    int stone = id == Forge ? 0x9b765b : 0x769094;
    rect(x - 19, y - 9, 38, 26, stone);
    rect(x - 14, y - 15, 28, 7, stone);
    rect(x - 9, y - 20, 18, 6, 0x675951);
    rect(x - 11, y - 5, 22, 19, 0x3c2b26);
    rect(x - 8, y + 5, 16, 7, 0xfc702d);
    rect(x - 3, y, 6, 11, 0xffc041);
    if (id == Furnace)
      rect(x - 19, y - 11, 38, 4, 0x7ae2d6);
    return;
  }
  if (id > 0) {
    blockIcon(id, x, y, 21, n == 0 && !p.affordable(id) ? .4f : 1.f);
    if (!blockTexture(id)) {
      string tag = string(itemName(id)).substr(0, 3);
      shadowed(x - 10, y - 4, tag, 0xfff4d8, 1);
    }
    return;
  }
  Tool tool = toolFor(id);
  glPushMatrix();
  glTranslated(x, y, 0);
  int steel = 0xc9dedd, brown = 0x99542f, gold = 0xffb64e;
  if (isStoneTool(tool))
    steel = 0x808681;
  if (tool == Tool::AK47) {
    glRotated(50, 0, 0, 1);
    rect(-2, -26, 4, 38, 0x687474);
    rect(-4, -14, 8, 10, 0xbd6831);
    rect(-5, -4, 10, 16, 0x3e4a4d);
    rect(-5, 12, 10, 12, 0x914626);
    for (int i = 0; i < 4; i++)
      rect(4 + 3 * i, -2 - i * i / 2, 4, 7, 0x778183);
  } else if (frontGun(tool)) {
    glRotated(48, 0, 0, 1);
    bool pistol = tool == Tool::SparkPistol;
    rect(-4, pistol ? -16 : -25, 8, pistol ? 16 : 25, 0xbaa168);
    rect(-7, -6, 14, 17, 0x525849);
    rect(-5, -3, 10, 4, pistol ? 0x7be4d5 : gold);
    if (pistol)
      rect(3, 5, 14, 9, brown);
    else
      rect(-5, 11, 10, 14, brown);
  } else if (isPick(tool) || isHatchet(tool)) {
    glRotated(40, 0, 0, 1);
    rect(-3, -20, 6, 44, brown);
    rect(-6, -18, 12, 9, steel);
    if (isPick(tool)) {
      for (int side : {-1, 1})
        for (int i = 1; i <= 3; i++)
          rect(side * i * 5 - 3, -18 + i * i, 6, 8 - i, steel);
    } else {
      rect(-16, -19, 12, 14, steel);
      rect(-19, -20, 4, 18, isStoneTool(tool) ? 0xafada3 : 0xfaffef);
    }
  } else if (isSword(tool)) {
    glRotated(45, 0, 0, 1);
    rect(-3, 10, 6, 14, brown);
    rect(-5, -21, 10, 31, steel);
    rect(-5, -21, 4, 31, isStoneTool(tool) ? 0xafada3 : 0xfaffef);
    rect(-3, -26, 6, 6, steel);
    rect(-13, 7, 26, 5, gold);
    rect(-5, 22, 10, 5, gold);
  } else if (tool == Tool::Spear || tool == Tool::Knife ||
             tool == Tool::Rifle) {
    glRotated(45, 0, 0, 1);
    if (tool == Tool::Rifle) {
      rect(-4, -24, 5, 28, 0x889599);
      rect(-6, -7, 11, 20, brown);
      rect(-7, 10, 15, 14, 0x79432c);
      rect(-6, -6, 11, 4, gold);
      rect(4, 1, 5, 6, 0x4e5e60);
    } else if (tool == Tool::Knife) {
      rect(-4, 4, 8, 17, brown);
      rect(-6, -15, 12, 18, steel);
      rect(-6, -21, 6, 6, steel);
      rect(-6, -15, 4, 18, 0xf7f8e9);
      rect(-10, 2, 20, 4, gold);
    } else {
      rect(-3, -14, 6, 40, brown);
      rect(-4, -10, 8, 6, gold);
      for (int i = 0; i < 4; i++)
        rect(-2 - i * 2, -26 + i * 4, 4 + i * 4, 4, steel);
      rect(-7, -11, 14, 3, 0xbf482a);
    }
  } else if (tool == Tool::Wiring || tool == Tool::Flask ||
             tool == Tool::PumpPlan) {
    rect(-10, -10, 20, 27, 0x458392);
    rect(-10, -6, 20, 5, 0x89dfd3);
    rect(-6, -16, 12, 6, steel);
    if (tool == Tool::Wiring)
      for (int dx : {-7, 3})
        rect(dx, -22, 4, 12, gold);
    if (tool == Tool::PumpPlan)
      rect(-16, -20, 34, 6, brown);
  } else if (tool == Tool::Berries || tool == Tool::Seeds ||
             tool == Tool::Meat || tool == Tool::Meal) {
    int tint = tool == Tool::Seeds  ? 0x9fcb70
               : tool == Tool::Meal ? gold
                                    : 0xe56348;
    rect(-15, -5, 30, 16, tint);
    rect(-10, -10, 20, 26, tint);
    rect(-8, -6, 8, 5, 0xffcb88);
    if (tool == Tool::Berries || tool == Tool::Seeds)
      rect(0, -16, 12, 6, 0x72a958);
    else
      rect(-14, 10, 28, 5, 0x8a4730);
  } else {
    int tint = tool == Tool::Pulse || tool == Tool::CometRocket ? 0x64f4ff
               : tool == Tool::Nova                             ? 0xcb95ff
                                                                : 0xff9944;
    if (tool == Tool::BlastOrb) {
      rect(-15, -10, 30, 20, tint);
      rect(-10, -15, 20, 30, tint);
      rect(-8, -9, 8, 8, 0xffefae);
    } else {
      glRotated(45, 0, 0, 1);
      rect(-9, -16, 18, 32, 0x687375);
      rect(-7, -19, 14, 7, tint);
      int bands = tool == Tool::Nova ? 3 : tool == Tool::Pulse ? 2 : 1;
      for (int i = 0; i < bands; i++)
        rect(-9, -7 + i * 6, 18, 3, tint);
      if (bands == 1)
        rect(-12, 9, 24, 6, steel);
    }
  }
  glPopMatrix();
}

static void slotBox(const Player &p, const Hotbar &bar, int i, int x, int y,
                    int size) {
  bool active = i == bar.active;
  rect(x, y, size, size, active ? 0xffb64e : 0x50605b, .95);
  int edge = active ? 3 : 1;
  rect(x + edge, y + edge, size - 2 * edge, size - 2 * edge,
       active ? 0x34382e : 0x111b1d, .98);
  int id = bar.slots[i], n = quantity(p, id);
  if (id)
    itemIcon(p, id, x + size / 2, y + size / 2);
  if (benchTool(id) && !p.hasTool(toolFor(id)))
    rect(x + edge, y + edge, size - 2 * edge, size - 2 * edge, 0x101719, .55);
  shadowed(x + 6, y + 6, to_string((i + 1) % 10), active ? 0xffc86b : 0xb1c2bb,
           1);
  if (n >= 0) {
    auto text = to_string(n);
    int scale = text.size() > 4 ? 1 : 2;
    shadowed(x + size - 5 - int(text.size()) * 6 * scale,
             y + size - 5 - 7 * scale, text, n ? 0xfff4d8 : 0x92978b, scale);
  }
}

static void hotbar(const Player &p, const Hotbar &bar, int width, int height) {
  glPushMatrix();
  float scale = min(1.f, width / 680.f);
  glTranslatef(width * .5f - 320 * scale, height - 92, 0);
  glScalef(scale, scale, 1);
  // Three continuous meters aligned with the ten slots.
  auto meter = [](int x, double value, int tint) {
    rect(x - 1, -18, 207, 10, 0x0a1113, .94);
    rect(x, -17, 205, 8, 0x303a39);
    rect(x, -17, round(205 * clamp(value, 0., 100.) / 100), 8, tint);
  };
  meter(1, p.health, 0xf05c52);
  meter(217, p.food, 0xf2af48);
  meter(433, p.water, 0x52bffa);
  for (int i = 0; i < 10; i++)
    slotBox(p, bar, i, i * 64 + 1, 0, 61);
  glPopMatrix();
}

// The ROBOT tab: a turning preview of your robot, and a row for each part
// of its look. Click the left or right half of a row (or use the arrow
// keys) to step through that part's options.
static void robotEditor(const Avatar &look, int row, int clock) {
  constexpr int gold = 0xffb64e, cream = 0xf6efd9, dim = 0xa1b3ad;
  using L = InventoryLayout;
  int bottom = L::robotY + L::robotRows * L::robotRowH;
  rect(L::left, L::grid, 270, bottom - L::grid, 0x253638);
  rect(L::left + 2, L::grid + 2, 266, bottom - L::grid - 4, 0x0f1b1e);
  label(L::left + 12, L::grid + 10, "COLONY UNIT", dim, 1);
  robotPreview(look, L::left + 135, (L::grid + bottom) / 2 + 4, 98, clock);
  label(L::left + 12, bottom - 18, "BUILT TO SETTLE. BUILT FOR WAR.", dim, 1);
  for (int i = 0; i < L::robotRows; i++) {
    int y = L::robotY + i * L::robotRowH;
    bool focus = i == row;
    rect(L::robotX, y, L::robotW, L::robotRowH - 3, focus ? gold : 0x253638);
    rect(L::robotX + 2, y + 2, L::robotW - 4, L::robotRowH - 7,
         focus ? 0x35423b : 0x142225);
    if (i == Avatar::Choices) {
      label(L::robotX + L::robotW / 2 - 54, y + 8, "RANDOMIZE",
            focus ? gold : cream);
      continue;
    }
    label(L::robotX + 14, y + 8, Avatar::choiceNames[i], focus ? gold : cream);
    int swatch = i == Avatar::Plating ? look.plating()
                 : i == Avatar::Trim  ? look.trim()
                 : i == Avatar::Glow  ? look.glow()
                                      : -1;
    if (swatch >= 0) {
      rect(L::robotX + 196, y + 5, 26, 16, 0x05090a);
      rect(L::robotX + 198, y + 7, 22, 12, swatch);
    }
    string name = look.optionName(i);
    int mid = L::robotX + 370;
    label(L::robotX + 250, y + 8, "-", focus ? gold : dim);
    label(mid - 6 * int(name.size()), y + 8, name, cream);
    label(L::robotX + L::robotW - 26, y + 8, "+", focus ? gold : dim);
  }
}

static void inventory(const Player &p, const Hotbar &bar,
                      const InventoryDrag &drag, bool atBench, int selected,
                      int width, int height, bool robotPage, int robotRow,
                      unsigned avatar, int clock) {
  InventoryLayout ui(width, height);
  constexpr int gold = 0xffb64e, cream = 0xf6efd9, dim = 0xa1b3ad,
                mint = 0x89d6ab;
  rect(0, 0, width, height, 0x050b0d, .66);
  glPushMatrix();
  glTranslatef(ui.x, ui.y, 0);
  glScalef(ui.scale, ui.scale, 1);
  rect(0, 0, ui.width, ui.height, 0x0d1719, .98);
  rect(0, 0, ui.width, 4, gold);
  label(24, 22, atBench ? "CRAFTING BENCH" : "INVENTORY", cream, 3);
  label(475, 28, "Q / E  TABS     ESC  CLOSE", dim);
  auto &pages = catalog(p.creative);
  int page = pageFor(selected, p.creative);
  if (page < 0)
    page = 0;
  if (robotPage) // the extra tab after the item pages
    page = pages.size();
  for (int i = 0; i <= int(pages.size()); i++) {
    int x = ui.left + i * ui.tabWidth;
    rect(x, ui.tabs, ui.tabWidth - 4, 32, i == page ? 0x34463e : 0x18292b);
    string title = i < int(pages.size()) ? pages[i].name : "ROBOT";
    int scale = title.size() > 6 ? 1 : 2;
    label(x + ui.tabWidth / 2 - 3 * scale * int(title.size()) - 2,
          ui.tabs + 16 - 3 * scale, title, i == page ? gold : dim, scale);
  }
  bool dragging = drag.moving && drag.id;
  if (dragging && drag.source >= 0 && drag.overPack)
    rect(ui.left - 3, ui.grid - 3, ui.columns * ui.cellWidth, 2 * ui.cellHeight,
         mint);
  if (robotPage)
    robotEditor(Avatar::unpack(avatar), robotRow, clock);
  auto &ids = robotPage ? pages[0].items : pages[page].items;
  for (int i = 0; i < ui.columns * 2 && !robotPage; i++) {
    int x = ui.left + i % ui.columns * ui.cellWidth,
        y = ui.grid + i / ui.columns * ui.cellHeight;
    bool focus = i < int(ids.size()) && ids[i] == selected;
    rect(x, y, 126, 82, focus ? gold : 0x253638);
    rect(x + 2, y + 2, 122, 78, focus ? 0x35423b : 0x142225);
    if (i >= int(ids.size()))
      continue;
    int id = ids[i], n = quantity(p, id);
    itemIcon(p, id, x + 63, y + 33);
    string title = itemName(id);
    int scale = title.size() > 9 ? 1 : 2;
    label(x + 63 - int(title.size()) * 3 * scale, y + 65 - 3 * scale, title,
          focus ? gold : cream, scale);
    if (benchTool(id) && !p.creative)
      label(x + 7, y + 8,
            p.hasTool(toolFor(id)) ? "OWNED"
            : p.affordable(id)     ? "READY"
                                   : "LOCKED",
            p.hasTool(toolFor(id)) ? mint
            : p.affordable(id)     ? gold
                                   : dim,
            1);
    else if (n >= 0)
      label(x + 7, y + 8, to_string(n), n ? mint : dim, 1);
    auto pos = ranges::find(bar.slots, id);
    if (pos != bar.slots.end()) {
      rect(x + 101, y + 4, 21, 18, 0x394744);
      label(x + 109, y + 9, to_string((pos - bar.slots.begin() + 1) % 10), gold,
            1);
    }
  }
  string info = robotPage ? "" : itemName(selected);
  if (robotPage) {
  } else if (hasRecipe(selected)) {
    const auto &r = recipeFor(selected);
    if (atBench) {
      auto ingredient = [&](int b, int need) {
        return string(b == IronOre ? "IRON ORE" : blockNames[b]) + " " +
               to_string(p.bag[b]) + "/" + to_string(need);
      };
      info += "   " + ingredient(r.firstItem, r.firstCount);
      if (r.secondCount)
        info += "   " + ingredient(r.secondItem, r.secondCount);
      bool owned = benchTool(selected) && p.hasTool(toolFor(selected));
      bool ready = !owned && p.affordable(selected);
      string text = owned   ? "OWNED"
                    : ready ? "CRAFT  /  ENTER"
                            : "NEED MATERIALS";
      rect(ui.craftX, ui.craftY, ui.craftW, ui.craftH, ready ? gold : 0x34463e);
      label(ui.craftX + ui.craftW / 2 - int(text.size()) * 6, ui.craftY + 13,
            text, ready ? 0x111b1d : cream);
    } else if (benchTool(selected) && p.hasTool(toolFor(selected)))
      info += "   /   AVAILABLE";
    else {
      info += "   /   " + cost(selected);
      if (!p.creative &&
          (benchTool(selected) || selected == Forge || selected == GunTurret))
        info += "   /   AT BENCH";
    }
  } else if (selected == item(Tool::Meat))
    info += "   /   LMB COOK";
  else if (selected == item(Tool::PumpPlan))
    info += "   /   4 ROCK + 2 IRON";
  else if (selected == Scrap)
    info += "   /   EQUIP AND RMB TO REPAIR 20 HP";
  else if (selected > 0)
    info += "   /   " + to_string(p.bag[selected]) + " IN PACK";
  label(24, 296, info, gold);
  if (!robotPage && hasRecipe(selected))
    label(24, 318, recipeFor(selected).description, dim, 1);
  label(24, 337, "HOTBAR", cream);
  label(180, 337,
        dragging && drag.source >= 0
            ? "DROP ABOVE TO REMOVE   /   DROP ON SLOT TO SWAP"
            : "DRAG TO A SLOT   /   PRESS 1-9 OR 0",
        mint);
  for (int i = 0; i < 10; i++) {
    int x = ui.left + i * ui.slotWidth;
    if (dragging && drag.target == i)
      rect(x - 2, ui.bar - 2, 78, 78, mint);
    slotBox(p, bar, i, x, ui.bar, 74);
    if (dragging && drag.source == i)
      rect(x, ui.bar, 74, 74, 0x0d1719, .72);
  }
  label(24, 457,
        "DRAG BACK TO THE PACK TO CLEAR A SLOT     ARROWS SELECT     CLICK "
        "ITEM THEN SLOT",
        dim, 1);
  if (dragging) {
    rect(drag.x - 25, drag.y - 25, 50, 50, 0x0d1719, .88);
    itemIcon(p, drag.id, drag.x, drag.y);
  }
  glPopMatrix();
}

// --- Aboard an airship
// --------------------------------------------------------
static string bearing(double a) {
  int deg = (int(round(a * 57.29578)) % 360 + 360) % 360;
  return to_string(deg + 1000).substr(1);
}
// A labelled bar for the ship panel.
static void shipBar(int x, int y, const string &name, double fill, int c,
                    const string &value) {
  label(x, y, name, 0xfff4d8);
  rect(x + 66, y + 1, 120, 10, 0x2a3538);
  rect(x + 66, y + 1, 120 * clamp(fill, 0., 1.), 10, c);
  label(x + 196, y, value, 0xfff4d8);
}
// What E would do at the spot the player stands, as a prompt.
static string deckPrompt(const Game &g, const Player &p) {
  auto &s = g.w.ships[p.aboard];
  int use = p.deckUse();
  if (use >= 0) {
    for (auto &[name, other] : g.people)
      if (&other != &p && other.aboard == p.aboard && other.station == use)
        return use ? "CANNON " + to_string(use) + " IS MANNED"
                   : "SOMEONE HAS THE HELM";
    return use ? "E MAN CANNON " + to_string(use) : "E TAKE THE HELM";
  }
  switch (Deck::Fitting(-2 - use)) {
  case Deck::Fitting::Generator:
    for (int item :
         {Log, Redwood, Plank, Thatch, Sticks, PineLeaves, SequoiaLeaves})
      if (p.bag[item] || p.creative)
        return s.fuel + Deck::biofuel(item) > Deck::MaxFuel
                   ? string("GENERATOR FULL")
                   : "E BURN " + string(blockNames[item]) + " FOR POWER";
    return "BIOFUEL: LOGS PLANKS STICKS LEAVES";
  case Deck::Fitting::Batteries:
    if (s.cells >= Deck::MaxCells)
      return "BATTERY BANK FULL";
    return p.bag[Battery] || p.creative ? "E FIT A BATTERY"
                                        : "CRAFT A BATTERY TO FIT HERE";
  case Deck::Fitting::Repairs:
    if (s.hull >= Deck::MaxHull)
      return "HULL IS SOUND";
    return p.bag[Plate] || p.creative ? "E REPAIR HULL  1 PLATE"
                                      : "REPAIRS NEED PLATES";
  default:
    return "";
  }
}
// The ship's condition at the top, and the controls for the station the
// player holds. Returns true at a station (the usual HUD is left out).
static bool shipHud(const HudView &v) {
  const Player &p = v.player;
  auto &s = v.g.w.ships[p.aboard];
  int width = v.width, height = v.height, cx = width / 2, cy = height / 2;
  int ink = 0x111b1d, cream = 0xfff4d8, gold = 0xffb64e, mint = 0x87e4ca;
  double cap = Deck::capacity(s);
  rect(cx - 170, 8, 340, 72, ink, .9);
  rect(cx - 170, 8, 340, 3, 0xb59259);
  label(cx - 156, 18,
        "AIRSHIP 0" + to_string(p.aboard + 1) + "   HDG " + bearing(s.yaw) +
            "   ALT " + to_string(int(s.y)),
        gold);
  shipBar(cx - 156, 40, "HULL", s.hull / Deck::MaxHull,
          s.hull > Deck::MaxHull * .35 ? 0x8ee05a : 0xff5a3c,
          to_string(int(s.hull)));
  int seconds = s.fuel / TicksPerSecond;
  shipBar(cx - 156, 58, "POWER", s.power / cap,
          s.power > 1 ? 0x52f2dc : 0xff5a3c,
          to_string(int(s.power)) +
              (s.fuel ? "  +" + to_string(seconds / 60) + ":" +
                            to_string(seconds % 60 + 100).substr(1)
                      : ""));
  if (s.power < 1 && !p.creative) {
    rect(cx - 170, 84, 340, 26, 0x5a1f1a, .9);
    label(cx - 156, 91, "NO POWER: FEED THE GENERATOR", cream);
  }
  if (p.station < 0) { // walking about: say what E would do here
    string prompt = deckPrompt(v.g, p);
    if (!prompt.empty()) {
      int w = int(prompt.size()) * 12 + 28;
      rect(cx - w / 2, cy + 40, w, 30, ink, .9);
      label(cx - w / 2 + 14, cy + 48, prompt, gold);
    }
    label(20, height - 120, "F4 CLIMB DOWN", cream);
    return false;
  }
  rect(0, height - 66, width, 66, ink, .92);
  rect(0, height - 70, width, 4, 0xb59259);
  if (p.piloting()) {
    label(34, height - 54,
          "W/S DRIVE   A/D TURN   SPACE/CTRL LIFT   HP " +
              to_string(int(p.health)),
          mint);
    string status = string(v.chase ? "F1 COCKPIT" : "F1 CHASE") +
                    "   E LEAVE HELM   F4 CLIMB DOWN";
    if (v.g.w.raids)
      status += v.g.w.dropDelay
                    ? "   RECHARGE " + to_string((v.g.w.dropDelay + 59) / 60)
                    : "   F6 DROP";
    label(34, height - 30, status, gold);
    return true;
  }
  // At a cannon: a gunsight, and whether it is ready.
  bool ready = !p.toolDelay && (p.creative || s.power >= Deck::ShotCost);
  int c = ready ? 0xffd27a : 0x7d908d;
  rect(cx - 22, cy - 1, 16, 2, c);
  rect(cx + 6, cy - 1, 16, 2, c);
  rect(cx - 1, cy - 22, 2, 16, c);
  rect(cx - 1, cy + 6, 2, 16, c);
  rect(cx - 2, cy - 2, 4, 4, c);
  label(34, height - 54,
        "CANNON " + to_string(p.station) + "   MOUSE AIM   LMB FIRE   HP " +
            to_string(int(p.health)),
        mint);
  label(34, height - 30,
        string(ready         ? "READY"
               : p.toolDelay ? "LOADING"
                             : "NO POWER") +
            "   E LEAVE CANNON   F4 CLIMB DOWN",
        gold);
  return true;
}

// --- In a tank ---------------------------------------------------------------
// Armour and the gun at the top, a gunsight, and the controls below.
static void tankHud(const HudView &v, const BattleTank &t) {
  const Player &p = v.player;
  int width = v.width, height = v.height, cx = width / 2, cy = height / 2;
  int ink = 0x111b1d, gold = 0xffb64e, mint = 0x87e4ca;
  rect(cx - 170, 8, 340, 54, ink, .9);
  rect(cx - 170, 8, 340, 3, 0x8a9466);
  label(cx - 156, 18,
        "TANK   HDG " + bearing(t.yaw) + "   GUN " + bearing(t.yaw + t.turret),
        gold);
  shipBar(cx - 156, 40, "ARMOR", t.armor / Armor::MaxArmor,
          t.armor > Armor::MaxArmor * .35 ? 0x8ee05a : 0xff5a3c,
          to_string(int(t.armor)));
  for (auto &[id, r] : v.g.w.walkers)
    if (r.alert && r.kind != Walker::Patrol) {
      rect(cx - 128, 69, 256, 24, ink, .9);
      label(cx - 115, 74, "WARDEN / TANK ALERT", 0xff9462);
      break;
    }
  bool ready = !p.toolDelay;
  int c = ready ? 0xffd27a : 0x7d908d;
  int sy = cy;
  rect(cx - 1, sy - 1, 3, 3, c);
  rect(cx - 30, sy - 1, 20, 2, c);
  rect(cx + 10, sy - 1, 20, 2, c);
  rect(cx - 1, sy + 8, 2, 14, c);
  for (int k = 1; k <= 3; k++) // range marks
    rect(cx - 6 + k, sy + 8 + 8 * k, 12 - 2 * k, 2, c);
  if (!ready) // reloading: a bar filling under the sight
    rect(cx - 30, sy + 46, 60 * (1 - p.toolDelay / double(Armor::Reload)), 3,
         0x7d908d);
  rect(0, height - 66, width, 66, ink, .92);
  rect(0, height - 70, width, 4, 0x8a9466);
  label(34, height - 54,
        "W/S DRIVE   A/D TURN   MOUSE TURRET   LMB FIRE   HP " +
            to_string(int(p.health)),
        mint);
  label(34, height - 30,
        string(ready ? "READY" : "LOADING") +
            (v.chase ? "   F1 GUN SIGHT" : "   F1 OUTSIDE VIEW") +
            "   E CLIMB OUT",
        gold);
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
  if (menu) {
    inventory(p, v.bar, v.drag, v.atBench, menu, width, height, v.robotPage,
              v.robotRow, v.avatar, g.clock);
    return;
  }
  if (p.operatingTurret()) {
    int tint = p.toolDelay ? gold : 0x83d8c5;
    for (int side : {-1, 1}) {
      rect(cx + side * 18 - 8, cy - 1, 16, 2, tint);
      rect(cx - 1, cy + side * 18 - 8, 2, 16, tint);
      rect(cx + side * 65 - 14, height - 93, 28, 93, 0x434d41);
      rect(cx + side * 65 - 14, height - 93, 28, 5, 0xbd9453);
    }
    rect(cx - 2, cy - 2, 4, 4, cream);
    rect(cx - 200, height - 55, 400, 36, ink, .95);
    label(cx - 180, height - 44, "GUN TURRET   LMB FIRE   E EXIT", tint);
    return;
  }
  if (v.front) {
    if (v.cameraBlocked)
      shadowed(cx - 168, cy, "STEP BACK OR PRESS F7 TO EXIT", cream);
    hotbar(p, v.bar, width, height);
    return;
  }
  if (v.speedShown) { // - or + just changed the creative speed
    string text = "FLY SPEED " + speedLabel(v.speedShown);
    int half = int(text.size()) * 6 + 14;
    rect(cx - half, cy - 92, 2 * half, 30, ink, .9);
    label(cx - half + 14, cy - 84, text, gold);
  }
  if (p.inTank)
    if (auto it = w.tanks.find(p.driving); it != w.tanks.end()) {
      tankHud(v, it->second);
      return;
    }
  BattleTank near;
  if (p.aboard >= 0) {
    if (shipHud(v))
      return; // at a station: the controls replace the usual HUD
  } else if (!titleView && p.tankInReach(w, near)) {
    string prompt = near.armor > 0               ? "E CLIMB INTO TANK"
                    : p.bag[Plate] || p.creative ? "E PATCH UP WRECK  1 PLATE"
                                                 : "WRECKED: PLATES TO REPAIR";
    int w = int(prompt.size()) * 12 + 28;
    rect(cx - w / 2, 18, w, 32, ink, .92);
    label(cx - w / 2 + 14, 27, prompt, gold);
  } else if (int dock = p.nearbyShip(w); dock >= 0 && tool == Tool::None &&
                                         !titleView && (width > 840 || !help)) {
    rect(cx - 136, 18, 272, 32, ink, .92);
    label(cx - 124, 27, "F4 BOARD AIRSHIP 0" + to_string(dock + 1), gold);
  }
  if (tool == Tool::Wiring && p.hasTool(tool) &&
      !(found && w.get(hit) == Bench)) {
    rect(20, 20, 236, 160, ink, 1);
    label(36, 35, "WIRING", cream, 3);
    label(36, 73, "OUT   CYAN", 0x60e2ec);
    label(36, 101, "IN    AMBER", gold);
    label(36, 133, "LIVE  GREEN", 0x54ebb6);
    rect(cx - 10, cy - 1, 20, 2, cream);
    rect(cx - 1, cy - 10, 2, 20, cream);
    deviceTags(w, p, cx, cy);
    wirePanel(w, p, cx, cy, height, hit, found);
    hotbar(p, v.bar, width, height);
    return;
  }
  // Top left: where and when. Everything else is at the bottom, or in
  // the H field guide.
  const int compact = height < 550;
  {
    int min = (720 + w.sunTime(g.clock) / 50) % 1440;
    auto num = [](int v) { return (v < 10 ? "0" : "") + to_string(v); };
    auto [x, y, z] = p.feet();
    rect(20, 20, 220, 74, ink, .8);
    rect(20, 20, 4, 74, gold);
    label(34, 29,
          num(min / 60) + "." + num(min % 60) + "  " +
              (snow && rain > .06 ? "SNOW"
                                  : weatherName(g.clock, w.isNight(g.clock))),
          cream);
    label(34, 52, region, 0xa6efd8);
    label(34, 75,
          to_string(x) + " / " + to_string(y) + " / " + to_string(z) +
              (p.creative ? "   CREATIVE" : ""),
          p.creative ? 0x76eaca : 0x9aa7a2, 1);
  }

  const int barTop = height - 92;
  int strip = barTop - 64;
  string warning = p.notice       ? "RESPAWNED / HALF SUPPLIES LOST"
                   : p.water < 20 ? "LOW WATER / FIND BLUE PUMP"
                   : p.food < 20  ? "LOW FOOD / FIND RED BERRIES"
                   : p.energy < 2 ? "EXHAUSTED / REST"
                                  : "";
  if (warning.empty() && p.salvageNotice)
    warning = "+3 SCRAP METAL   +1 ELECTRONIC PARTS";
  if (!warning.empty()) {
    int half = warning.size() * 6;
    rect(cx - half - 10, strip - 35, 2 * half + 20, 27, ink, .9);
    label(cx - half, strip - 28, warning, 0xff986f);
  }
  rect(cx - 9, cy - 1, 18, 2, cream);
  rect(cx - 1, cy - 9, 2, 18, cream);
  if (p.mining.ticks) {
    rect(cx - 42, cy - 25, 84, 8, ink);
    rect(cx - 40, cy - 23, 80.f * p.mining.ticks / p.mining.duration, 4, gold);
  }
  Animal animal;
  for (auto &[home, r] : w.walkers)
    if (r.alert) {
      rect(cx - 91, 82, 182, 24, ink, .85);
      label(cx - 78, 87, "WARDEN ALERT", 0xff9462);
      break;
    }
  if (auto *r = p.findWalker(w, 36)) {
    rect(cx - 115, cy + 22, 230, 35, ink, .92);
    label(cx - 98, cy + 26,
          r->kind == Walker::Brute ? "BRUTE WARDEN"
          : r->kind == Walker::Arc ? "ARC WARDEN"
          : r->alert               ? "WARDEN / ALERT"
                                   : "WARDEN / PATROL",
          cream);
    rect(cx - 98, cy + 47, 196. * r->hp / Walker::MaxHP, 4,
         r->alert ? 0xff6243 : 0x67dfca);
  } else if (p.findWalker(w, 3.5, true)) {
    rect(cx - 132, cy + 22, 264, 28, ink, .92);
    label(cx - 117, cy + 29, "E  SALVAGE WARDEN", gold);
  } else if (p.hasTool(tool) &&
             (tool == Tool::Rifle || frontGun(tool) || tool == Tool::Spear ||
              isSword(tool)) &&
             p.findAnimal(w,
                          tool == Tool::Spear ? SpearRange
                          : isSword(tool)     ? 3.5
                                              : gunRange(tool),
                          animal)) {
    rect(cx - 138, cy + 22, 276, 28, ink, .92);
    label(cx - 124, cy + 29, animal.dead ? "KNIFE TO HARVEST" : "LMB HUNT",
          cream);
  } else if (tool == Tool::Knife && p.hasTool(tool) &&
             p.findAnimal(w, 3, animal)) {
    rect(cx - 138, cy + 22, 276, 28, ink, .92);
    label(cx - 124, cy + 29, animal.dead ? "LMB HARVEST MEAT" : "LMB HUNT",
          cream);
  } else if (found) {
    int type = w.get(hit);
    string n = blockNames[type];
    if (type == Scrap)
      n = "LMB  COLLECT SCRAP";
    if ((type == Hull || type == Grating) && !w.isEdited(hit))
      n = "HOLD LMB  SALVAGE SCRAP";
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
      string hints =
          type == Door     ? "E OPEN/CLOSE Q ROTATE"
          : type == Window ? "Q ROTATE"
          : type == Bench
              ? (p.creative ? "E REST  Q ROTATE" : "E CRAFT AND REST  Q ROTATE")
          : type == GunTurret ? "E CONTROL TURRET"
          : type == Forge
              ? (w.machines.at(hit).stock || w.machines.at(hit).input
                     ? "E LOAD IRON / LOG / COAL   T TAKE"
                     : "E LOAD IRON / LOG / COAL   Q UPGRADE 2 INGOTS")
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
  hotbar(p, v.bar, width, height);
  // When you pick another slot, its name shows above the hotbar for a
  // moment and then goes away.
  {
    static int shownSlot = -1;
    static Uint64 changedAt = 0;
    Uint64 now = SDL_GetTicks();
    if (v.bar.selected() != shownSlot) {
      shownSlot = v.bar.selected();
      changedAt = now;
    }
    if (shownSlot && now - changedAt < 1500 && warning.empty() &&
        (!hasRecipe(shownSlot) || (benchTool(shownSlot) && p.hasTool(tool)))) {
      string n = itemName(shownSlot);
      int half = 6 * n.size();
      rect(cx - half - 8, barTop - 92, 2 * half + 16, 24, ink, .75);
      label(cx - half, barTop - 87, n, cream);
    }
  }
  if ((!p.hasTool(tool) ||
       (tool == Tool::None && (p.in.slot == Forge || p.in.slot == GunTurret) &&
        !p.creative && !p.bag[p.in.slot])) &&
      warning.empty()) {
    string hint =
        string(itemName(v.bar.selected())) + " / CRAFT AT BENCH IN CAMP";
    int half = 6 * hint.size();
    rect(cx - half - 10, strip - 35, 2 * half + 20, 28, ink, .95);
    label(cx - half, strip - 28, hint, gold);
  } else if (tool == Tool::None && p.in.slot == Scrap && warning.empty()) {
    string hint = !p.creative && !p.bag[Scrap] ? "NEED SCRAP METAL"
                  : p.health >= 100            ? "FULL HEALTH"
                                               : "RMB  REPAIR 20 HP";
    label(cx - int(hint.size()) * 6, strip - 28, hint, gold);
  } else if (tool == Tool::Flask && warning.empty()) {
    string hint = p.creative ? "RMB  POUR OR SCOOP WATER   R DRINK"
                             : "FLASK " + to_string(p.flask) +
                                   "/3   RMB  POUR OR SCOOP   R DRINK";
    int half = 6 * hint.size();
    rect(cx - half - 10, strip - 35, 2 * half + 20, 28, ink, .95);
    label(cx - half, strip - 28, hint, gold);
  } else if (tool == Tool::None && hasRecipe(p.in.slot) && warning.empty()) {
    string n = blockNames[p.in.slot];
    if (p.creative)
      n += " / RMB BUILD FREE";
    else if (!p.bag[p.in.slot])
      n += (p.affordable(p.in.slot) ? " / RMB BUILD / " : " / NEED / ") +
           cost(p.in.slot);
    else
      n += " / " + to_string(p.bag[p.in.slot]) + " / RMB BUILD";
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
    for (auto line : {"WASD MOVE  SPACE JUMP", "LMB MINE   RMB BUILD",
                      "1-9 AND 0 SELECT", "I INVENTORY", "SHIFT SPRINT",
                      "E  HARVEST OR REFILL", "G GROW Y COOK", "ESC PAUSE",
                      p.creative        ? "F2 SURVIVAL  +/- SPEED"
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
  if (w.inWater(p.x, p.y, p.z)) {
    rect(cx - 142, 18, 284, 30, ink, .86);
    label(cx - 125, 26, "SPACE SURFACE / CTRL", 0x89ddf2);
  }
}
