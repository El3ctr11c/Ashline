// ===========================================================================
//  hud.cpp  —  the 2D overlay: meters, hotbar, hints, inventory, wiring panel
// ===========================================================================
//  Drawn after the 3D scene with an orthographic projection in which one
//  unit is one pixel and (0, 0) is the top-left corner of the window.
#include "render_parts.hpp"
using namespace std;

static string machineInfo(const Machine &m) {
  string s = blockNames[m.type];
  s += m.active == 0 ? " / OFF" : m.active == 1 ? " / RUN" : " / GRID";
  if (m.type >= Door)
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

static void inventory(const Player &p, int selected, int width, int height) {
  int ink = 0x0d1719, dim = 0x91a6a3, cream = 0xf6efd9, gold = 0xffb64e,
      green = 0x89d6ab;
  rect(0, 0, width, height, 0x050b0d, .62);
  float scale = min({1.f, width / 940.f, height / 550.f});
  glPushMatrix();
  glTranslatef(width / 2.f - 450 * scale, height / 2.f - 248 * scale, 0);
  glScalef(scale, scale, 1);
  rect(0, 0, 900, 496, ink, .98);
  rect(0, 0, 900, 4, gold);
  label(24, 22, "FIELD INVENTORY", cream, 3);
  label(684, 27, "I / ESC   CLOSE", dim);
  rect(22, 66, 856, 1, 0x34494b);
  label(24, 84, "PACK", gold);
  label(320, 84,
        selected >= Door    ? "HOME 3/3"
        : selected >= Solar ? "UTILITIES 2/3"
                            : "WORKSHOP 1/3",
        gold);
  label(514, 84, "BUILD COST", dim);
  label(789, 84, "KITS", dim);
  int i = 0;
  for (int b : {Soil, Rock, Log, Plank, Brick, IronOre, Sand, Ingot, Plate}) {
    int y = 118 + 25 * i;
    rect(25, y, 14, 14,
         b < Ingot    ? palette[b]
         : b == Ingot ? 0xdad1bb
                      : 0x829aa5);
    label(50, y, to_string(++i) + "  " + blockNames[b],
          p.in.slot == b ? gold : cream);
    label(212, y, to_string(p.bag[b]), green);
  }
  label(24, 353, "MEAT " + to_string(p.meat) + "  MEALS " + to_string(p.meals),
        gold);
  label(24, 375, "BERRIES " + to_string(p.berries), 0xf19470);
  label(24, 399, "SEEDS   " + to_string(p.seeds), green);
  label(24, 423, "WATER   " + to_string(p.flask) + "/3", 0x83cee8);
  rect(285, 80, 1, 358, 0x34494b);
  int first = selected >= Door ? Door : selected >= Solar ? Solar : Generator;
  for (int b = first; b < (first == Door    ? Count
                           : first == Solar ? Door
                                            : Crate + 1);
       b++) {
    int y = 114 + 27 * (b - first);
    auto r = recipes[b - Generator];
    int kits = min(p.bag[r.firstItem] / r.firstCount,
                   p.bag[r.secondItem] / r.secondCount);
    if (b == selected) {
      rect(306, y - 6, 570, 26, 0x34423d);
      rect(306, y - 6, 4, 26, gold);
    }
    rect(322, y, 14, 14, finishes[b - Generator]);
    label(349, y, blockNames[b], b == selected ? gold : cream);
    label(514, y, cost(b), kits ? cream : dim);
    label(798, y, p.creative ? "FREE" : to_string(kits),
          (kits || p.creative) ? green : dim);
  }
  label(320, 391, recipes[selected - Generator].description, gold);
  label(320, 419, "ARROWS PAGE/ROW  ENTER EQUIP  RMB BUILD", cream);
  rect(22, 452, 856, 1, 0x34494b);
  label(24, 467, "E LOAD    T TAKE    Q TURN BELT    M MUTE    N NEXT TRACK",
        dim);
  glPopMatrix();
}

void drawHud(const HudView &v) {
  // Unpack the view so the code below can use short local names.
  Game &g = v.g;
  World &w = g.w;
  const Player &p = v.player, &eye = v.eye;
  const int width = v.width, height = v.height, menu = v.menu;
  const bool help = v.help, titleView = v.titleView, chase = v.chase,
             snow = v.snow, found = v.found;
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
  rect(20, 20, 236, 59, ink, .88);
  rect(20, 20, 5, 59, gold);
  label(36, 29, "ASHLINE", cream, 3);
  auto [x, y, z] = p.feet();
  label(36, 57, to_string(x) + " / " + to_string(y) + " / " + to_string(z),
        gold);
  const int compact = height < 550;
  int row = compact ? 15 : 21;
  rect(20, 79, 236, 4 * row + 14, ink, .8);
  auto meter = [&](int i, string name, double value, int tint) {
    int t = 88 + i * row;
    label(34, t, name, cream, compact ? 1 : 2);
    rect(101, t + 2, 100, 8, 0x354345);
    rect(101, t + 2, clamp(value, 0., 100.), 8, value < 20 ? 0xff5036 : tint);
    label(210, t, to_string(int(ceil(value))), cream, compact ? 1 : 2);
  };
  meter(0, "HP", p.health, 0xf27352);
  meter(1, "FOOD", p.food, 0xe4b750);
  meter(2, "WATER", p.water, 0x69cee3);
  meter(3, "STA", p.energy, 0x94bd72);
  int strip = height - 127;
  rect(cx - 252, strip, 501, 29, ink, .88);
  label(cx - 238, strip + 7, "F EAT " + to_string(p.berries), 0xff9773);
  label(cx - 95, strip + 7, "R DRINK " + to_string(p.flask) + "/3", 0x82def0);
  label(cx + 93, strip + 7, "G SEEDS " + to_string(p.seeds), 0xc7dd85);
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
    rect(l, t, 69, 70, ink, .89);
    rect(l, t, 69, 3, active ? gold : 0x61716b);
    rect(l + 8, t + 11, 18, 18, palette[b]);
    label(l + 35, t + 13, to_string(p.bag[b]), cream);
    label(l + 6, t + 41, blockNames[b], active ? gold : cream);
    label(l + 6, t + 59, to_string(i), cream, 1);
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
  rect(20, 92 + 4 * row, 236, 29, ink, .88);
  label(34, 99 + 4 * row, "I  INVENTORY", gold);
  rect(20, 121 + 4 * row, 236, 26, ink, .89);
  label(34, 127 + 4 * row,
        p.creative        ? "F2  CREATIVE ON"
        : w.allowCreative ? "F2  SURVIVAL"
                          : "SURVIVAL LOCKED",
        p.creative ? 0x76eaca : cream);
  if (p.creative && height > 480) {
    rect(20, 147 + 4 * row, 236, 56, ink, .89);
    label(34, 155 + 4 * row, "SPACE/CTRL FLY", cream);
    label(34, 178 + 4 * row, "Z X V  0 ROCKET", gold);
  }
  if (height > 580) {
    int min = (720 + g.clock / 50) % 1440;
    auto num = [](int v) { return (v < 10 ? "0" : "") + to_string(v); };
    rect(20, 233 + 4 * row, 236, 27, ink, .9);
    label(34, 240 + 4 * row,
          num(min / 60) + "." + num(min % 60) + "  " +
              (snow && rain > .06 ? "SNOW" : weatherName(g.clock)),
          cream);
  }
  if (height > 650) {
    rect(20, 288 + 4 * row, 236, 28, ink, .9);
    label(34, 295 + 4 * row, region, 0xa6efd8);
  }
  if (height > 630) {
    rect(20, 260 + 4 * row, 236, 28, ink, .9);
    label(34, 267 + 4 * row, p.meals ? "Y COOK  U EAT" : "K KNIFE  Y COOK",
          gold);
  }
  if (height > 535) {
    rect(20, 204 + 4 * row, 236, 28, ink, .9);
    label(34, 211 + 4 * row, "L   WIRING", 0x60e2ec);
  }
  if (help) {
    int l = width - 310;
    rect(l, 20, 290, compact ? 166 : 279, ink, .86);
    label(l + 14, 34, "FIELD GUIDE     H HIDE", gold);
    int t = compact ? 54 : 62;
    for (auto line :
         {"WASD MOVE  SPACE JUMP", "LMB MINE   RMB BUILD",
          "1-7 SELECT  ESC EXIT", "C  1 LOG  / 4 PLANK", "B  2 ROCK / 2 BRICK",
          "SHIFT SPRINT", "E  HARVEST OR REFILL", "G  SEED + WATER",
          "P  4 ROCK + 2 IRON", "K KNIFE  Y COOK", "U EAT MEAL"}) {
      label(l + 14, t, line, cream, compact ? 1 : 2);
      t += compact ? 11 : 21;
    }
  }
  if (help && height > 480) {
    int top = compact ? 189 : 302;
    rect(width - 310, top, 290, 76, ink, .89);
    label(width - 296, top + 7, "AIRSHIPS   X / Z", gold);
    for (int i = 0; i < int(w.ships.size()); ++i) {
      auto &s = w.ships[i];
      label(width - 296, top + 29 + i * 21,
            "0" + to_string(i + 1) + "  " + to_string(int(floor(s.x))) + " / " +
                to_string(int(floor(s.z))),
            cream);
    }
  }
  if (w.swimming(p.x, p.y, p.z)) {
    rect(cx - 142, 18, 284, 30, ink, .86);
    label(cx - 125, 26, "SPACE SURFACE / CTRL", 0x89ddf2);
  }
  if (menu)
    inventory(p, menu, width, height);
}
