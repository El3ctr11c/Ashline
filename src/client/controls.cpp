// ===========================================================================
//  controls.cpp  —  keyboard and mouse -> Input
// ===========================================================================
//  Two kinds of input reach the simulation:
//    * Held keys (WASD, Space, Shift, Ctrl) are sampled every frame into
//      Input::keys as Move:: bit flags.          -> sampleHeldKeys()
//    * Key presses and clicks become one Action for the next tick.
//                                                 -> handleEvent()
//  Some keys only affect the client (music, help panel, held tool, the
//  inventory screen) and never reach the simulation at all.
#include "audio/effects.hpp"
#include "audio/music.hpp"
#include "client/client.hpp"
#include <fstream>
#include <random>
using namespace std;

static const char *layoutFile(bool creative) {
  return creative ? "ashline-hotbar-creative.cfg"
                  : "ashline-hotbar-survival.cfg";
}
// Our robot's look is a personal preference, kept across worlds.
void ClientState::loadAvatar() {
  unsigned code;
  if (ifstream("ashline-avatar.cfg") >> code)
    avatar = Avatar::unpack(code).pack();
}
void ClientState::saveAvatar() const {
  ofstream("ashline-avatar.cfg") << avatar << "\n";
}
void ClientState::selectSlot(int index) {
  bar.active = index;
  Tool next = toolFor(bar.selected());
  if (tool == Tool::Wiring && next != tool)
    in.action = Action::WireCancel;
  tool = next;
  // Only actual block IDs belong in the simulation's placement slot.
  // A non-material plan keeps E from depositing an unrelated item in crates.
  in.slot = tool == Tool::None ? bar.selected() : Bench;
}
void ClientState::syncBar(bool creative) {
  if (barReady && creativeBar == creative)
    return;
  Tool preset = barReady ? Tool::None : tool;
  drag = {};
  pinned = false;
  barReady = true;
  creativeBar = creative;
  bar = Hotbar{};
  if (saveBar) {
    ifstream file(layoutFile(creative));
    bar.read(file, creative);
  }
  if (preset != Tool::None) {
    auto it = ranges::find(bar.slots, item(preset));
    if (it == bar.slots.end())
      bar.assign(9, item(preset));
    bar.active = ranges::find(bar.slots, item(preset)) - bar.slots.begin();
  }
  if (menu && pageFor(menu, creative) < 0)
    menu = bar.inventorySelection();
  selectSlot(bar.active);
}

static void updateBar(ClientState &c, int index, Effects &effects) {
  c.selectSlot(index);
  c.pinned = false;
  effects.cue(Cue::Click);
  if (c.saveBar) {
    ofstream file(layoutFile(c.creativeBar));
    c.bar.write(file);
  }
}

static void bindSlot(ClientState &c, int index, Effects &effects) {
  c.bar.assign(index, c.menu);
  updateBar(c, index, effects);
}

static void requestCraft(ClientState &c) {
  if (c.atBench && hasRecipe(c.menu)) {
    c.craftId = c.menu;
    c.in.action = Action::Craft;
  }
}

// The ROBOT tab: step one part of the look to its next (+1) or previous
// (-1) option, or roll a whole new robot on the RANDOMIZE row.
static void changeRobot(ClientState &c, int row, int step, Effects &effects) {
  Avatar look = Avatar::unpack(c.avatar);
  if (row == Avatar::Choices) {
    static mt19937 rng(random_device{}());
    for (int i = 0; i < Avatar::Choices; i++)
      look.pick[i] = rng() % Avatar::options[i];
  } else {
    int n = Avatar::options[row];
    look.pick[row] = (look.pick[row] + step + n) % n;
  }
  c.avatar = look.pack();
  c.saveAvatar();
  effects.cue(Cue::Click);
}

static void inventoryMouse(const SDL_Event &e, ClientState &c,
                           Effects &effects) {
  bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
  bool up = e.type == SDL_EVENT_MOUSE_BUTTON_UP;
  bool motion = e.type == SDL_EVENT_MOUSE_MOTION;
  if (!motion && e.button.button != SDL_BUTTON_LEFT)
    return;
  auto &drag = c.drag;
  auto *win =
      SDL_GetWindowFromID(motion ? e.motion.windowID : e.button.windowID);
  int w, h, pw, ph;
  if (!win || !SDL_GetWindowSize(win, &w, &h) ||
      !SDL_GetWindowSizeInPixels(win, &pw, &ph) || min({w, h, pw, ph}) <= 0) {
    drag = {};
    return;
  }
  InventoryLayout ui(pw, ph);
  int x =
      floor(((motion ? e.motion.x : e.button.x) * pw / w - ui.x) / ui.scale);
  int y =
      floor(((motion ? e.motion.y : e.button.y) * ph / h - ui.y) / ui.scale);
  if (down && c.atBench && x >= ui.craftX && x < ui.craftX + ui.craftW &&
      y >= ui.craftY && y < ui.craftY + ui.craftH) {
    requestCraft(c);
    return;
  }
  int col = x - ui.left;
  auto &pages = catalog(c.creativeBar);
  bool grid = col >= 0 && col < ui.columns * ui.cellWidth && y >= ui.grid &&
              y < ui.grid + 2 * ui.cellHeight;
  // One tab per item page, then the ROBOT tab.
  int tab = col >= 0 && col < int(pages.size() + 1) * ui.tabWidth &&
                    y >= ui.tabs && y < ui.tabs + 32
                ? col / ui.tabWidth
                : -1;
  int slot =
      col >= 0 && col < 10 * ui.slotWidth && y >= ui.bar && y < ui.bar + 74
          ? col / ui.slotWidth
          : -1;

  if (c.robotPage) {
    grid = false; // the editor covers the item grid
    int row = (y - ui.robotY) / ui.robotRowH;
    if (x >= ui.robotX && x < ui.robotX + ui.robotW && y >= ui.robotY &&
        row < ui.robotRows) {
      c.robotRow = row;
      if (down) // left half steps back, right half steps forward
        changeRobot(c, row, x < ui.robotX + ui.robotW / 2 ? -1 : 1, effects);
      return;
    }
  }
  if (down)
    drag = {};
  if (drag.id || drag.source >= 0) {
    drag.x = x;
    drag.y = y;
    drag.moving |= hypot(x - drag.startX, y - drag.startY) >= 5;
    drag.target = slot;
    drag.overPack = grid || tab == pageFor(Soil, c.creativeBar);
    if (!up)
      return;
    auto drop = drag;
    drag = {};
    if (!drop.moving) {
      if (slot >= 0 && slot == drop.source) {
        if (c.pinned)
          bindSlot(c, slot, effects);
        else if (drop.id)
          c.menu = drop.id;
      }
      return;
    }
    c.pinned = false;
    if (!drop.id)
      return;
    if (slot >= 0 && slot != drop.source) {
      c.menu = drop.id;
      bindSlot(c, slot, effects);
    } else if (drop.source >= 0 && drop.overPack) {
      c.menu = drop.id; // reveal the item's home category
      c.bar.assign(drop.source, 0);
      updateBar(c, c.bar.active, effects);
    }
    return;
  }
  if (up)
    return;
  if (down && tab >= 0) {
    c.robotPage = tab == int(pages.size());
    if (!c.robotPage)
      c.menu = pages[tab].items.front();
    c.pinned = false;
  } else if (grid) {
    auto &ids = pages[pageFor(c.menu, c.creativeBar)].items;
    int i = (y - ui.grid) / ui.cellHeight * ui.columns + col / ui.cellWidth;
    if (i < int(ids.size()) && (down || (!c.pinned && !c.atBench))) {
      c.menu = ids[i];
      c.pinned = down;
      if (down)
        drag = {c.menu, -1, x, y};
    }
  } else if (down && slot >= 0)
    drag = {c.bar.slots[slot], slot, x, y};
}

static void inventoryKey(ClientState &c, SDL_Keycode key, Effects &effects) {
  auto &pages = catalog(c.creativeBar);
  int page = pageFor(c.menu, c.creativeBar);
  int count = pages.size() + 1; // the item pages, then ROBOT
  if (c.robotPage) {
    if (key == SDLK_Q || key == SDLK_E) {
      c.robotPage = false;
      c.menu = pages[key == SDLK_Q ? count - 2 : 0].items.front();
    }
    if (key == SDLK_UP || key == SDLK_DOWN)
      c.robotRow = (c.robotRow + (key == SDLK_UP ? -1 : 1) +
                    InventoryLayout::robotRows) %
                   InventoryLayout::robotRows;
    if (key == SDLK_LEFT || key == SDLK_RIGHT)
      changeRobot(c, c.robotRow, key == SDLK_LEFT ? -1 : 1, effects);
    if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) &&
        c.robotRow == Avatar::Choices)
      changeRobot(c, c.robotRow, 1, effects);
    return;
  }
  auto &ids = pages[page].items;
  int i = ranges::find(ids, c.menu) - ids.begin(), n = ids.size();
  constexpr int cols = InventoryLayout::columns;
  c.pinned = false;
  if (key == SDLK_Q || key == SDLK_E) {
    int next = (page + (key == SDLK_Q ? count - 1 : 1)) % count;
    if (next == count - 1)
      c.robotPage = true;
    else
      c.menu = pages[next].items.front();
    return;
  }
  if (key == SDLK_LEFT)
    i = (i + n - 1) % n;
  if (key == SDLK_RIGHT)
    i = (i + 1) % n;
  if (key == SDLK_UP || key == SDLK_DOWN)
    i = i >= cols ? i - cols : i + cols < n ? i + cols : i;
  c.menu = ids[i];
}

void handleEvent(const SDL_Event &e, ClientState &c, Game &g, Music &music,
                 Effects &effects, Store *db) {
  Input &in = c.in;
  int &menu = c.menu;
  Tool &tool = c.tool;
  if (e.type == SDL_EVENT_QUIT)
    c.running = false;
  if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
    c.drag = {};
    c.pinned = false;
  }
  if (menu && pageFor(menu, c.creativeBar) < 0)
    menu = c.bar.inventorySelection();
  if (menu && (e.type == SDL_EVENT_MOUSE_MOTION ||
               e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
               e.type == SDL_EVENT_MOUSE_BUTTON_UP)) {
    inventoryMouse(e, c, effects);
    return;
  }
  if (!menu && e.type == SDL_EVENT_MOUSE_MOTION) {
    double turn = .0028 * c.mouseSpeed; // radians per pixel of movement
    in.yaw = remainder(in.yaw + e.motion.xrel * turn, 6.283185);
    in.pitch = clamp(in.pitch - e.motion.yrel * turn, -1.55, 1.55);
  }
  if (!menu && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
    in.action = e.button.button == SDL_BUTTON_LEFT    ? Action::Primary
                : e.button.button == SDL_BUTTON_RIGHT ? Action::Place
                                                      : Action::None;
  if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat)
    return;
  auto k = e.key.key;
  c.drag = {};
  bool piloting =
      c.ready && (g.people.at(c.id).piloting() || g.people.at(c.id).inTank);

  // --- Keys that work outside the inventory and end handling --------------
  if (!menu && k == SDLK_F1 && piloting) {
    g.w.chase = !g.w.chase; // cockpit / chase camera, or tank gun sight
    return;
  }
  if (!menu && k == SDLK_F4) {
    in.action = Action::Helm;
    tool = Tool::None;
    return;
  }
  if (!menu && k == SDLK_F6) {
    in.action = Action::DropBomb;
    return;
  }
  // - and + (= on the main keys) change the creative flying speed.
  bool slower = k == SDLK_MINUS || k == SDLK_KP_MINUS,
       faster = k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_KP_PLUS;
  if (!menu && (slower || faster) && c.ready && g.people.at(c.id).creative) {
    c.speedStep = faster ? 1 : -1;
    return;
  }

  // --- Client-only settings -------------------------------------------------
  if (k == SDLK_J)
    effects.toggle();
  if (k == SDLK_F2 && !menu) {
    in.action = Action::ToggleCreative;
    tool = Tool::None;
    return;
  }
  if (k == SDLK_M)
    music.toggle();
  if (k == SDLK_N)
    music.skip();

  if (!menu && k == SDLK_E && c.ready && c.camera != CameraView::Front &&
      !g.people.at(c.id).operatingTurret() && !g.people.at(c.id).creative &&
      g.people.at(c.id).facingBench(g.w)) {
    c.atBench = true;
    menu = benchTool(c.bar.selected()) ? c.bar.selected() : item(Tool::Spear);
    c.pinned = false;
    c.waitRelease = true;
    in.action = Action::Use; // keep the bench's original rest effect
    return;
  }
  if (c.ready && g.people.at(c.id).operatingTurret() && !menu &&
      (k == SDLK_I || k == SDLK_TAB))
    return;
  // --- Inventory screen -----------------------------------------------------
  if (k == SDLK_I || k == SDLK_TAB || (menu && k == SDLK_ESCAPE)) {
    effects.cue(Cue::Click);
    c.atBench = false;
    menu = menu ? 0 : c.bar.inventorySelection();
    c.robotPage = false;
    c.pinned = false;
    c.waitRelease = true;
    in.action = Action::None;
    return;
  }
  int index = k == SDLK_0                  ? 9
              : k >= SDLK_1 && k <= SDLK_9 ? int(k - SDLK_1)
                                           : -1;
  if (menu) {
    if (k == SDLK_RETURN && c.atBench && !c.robotPage)
      requestCraft(c);
    else if (index >= 0 && !c.robotPage)
      bindSlot(c, index, effects);
    else
      inventoryKey(c, k, effects);
    return;
  }
  if (index >= 0) {
    if (!piloting)
      c.selectSlot(index);
    return;
  }

  // --- One-shot actions -----------------------------------------------------
  if (k == SDLK_Y)
    in.action = Action::Cook;
  if (k == SDLK_U)
    in.action = Action::EatMeal;
  if (k == SDLK_T)
    in.action = Action::Take;
  if (k == SDLK_Q)
    in.action = Action::Rotate;
  if (k == SDLK_C)
    in.action = Action::CraftPlanks;
  if (k == SDLK_B)
    in.action = Action::CraftBricks;
  if (k == SDLK_E)
    in.action = Action::Use;
  if (k == SDLK_F)
    in.action = Action::EatBerries;
  if (k == SDLK_R)
    in.action = Action::Drink;
  if (k == SDLK_G)
    in.action = Action::Plant;
  if (k == SDLK_P)
    in.action = Action::BuildPump;

  // --- Session --------------------------------------------------------------
  if (k == SDLK_ESCAPE || k == SDLK_F10)
    c.pauseRequested = true;
  if (k == SDLK_H)
    c.help = !c.help;
  if (k == SDLK_O)
    c.minimap = !c.minimap;
  if (k == SDLK_F7 && !piloting) {
    c.camera = c.camera == CameraView::FirstPerson ? CameraView::Behind
               : c.camera == CameraView::Behind    ? CameraView::Front
                                                   : CameraView::FirstPerson;
    c.waitRelease = true;
  }
  if (k == SDLK_F5 && db)
    db->save(g);
}

void sampleHeldKeys(ClientState &c, const Player &player) {
  auto keys = SDL_GetKeyboardState(nullptr);
  int &bits = c.in.keys;
  bits = 0;
  if (keys[SDL_SCANCODE_W])
    bits |= Move::Forward;
  if (keys[SDL_SCANCODE_S])
    bits |= Move::Back;
  if (keys[SDL_SCANCODE_A])
    bits |= Move::Left;
  if (keys[SDL_SCANCODE_D])
    bits |= Move::Right;
  if (keys[SDL_SCANCODE_SPACE])
    bits |= Move::Up;
  if (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT])
    bits |= Move::Sprint;
  if (keys[SDL_SCANCODE_LCTRL])
    bits |= Move::Down;
  // Creative weapons are dropped when creative mode is switched off.
  if (isWeapon(c.tool) && !player.creative)
    c.tool = Tool::None;
  if (c.menu)
    bits = 0; // the inventory screen freezes the player
}

void prepareTickAction(ClientState &c, SDL_MouseButtonFlags buttons,
                       bool mounted) {
  Action &action = c.in.action;
  if (c.waitRelease) {
    c.waitRelease = buttons != 0;
    buttons = 0;
  }
  if (mounted) {
    if (!c.menu && action == Action::None && (buttons & SDL_BUTTON_LMASK))
      action = Action::Primary;
    return;
  }
  // Portrait view faces the player, so the interaction target is off camera.
  if (c.camera == CameraView::Front && c.lastAboard < 0) {
    buttons = 0;
    if (action == Action::Primary || action == Action::Place)
      action = Action::None;
  }
  // Holding a mouse button repeats mining/building every tick (the
  // simulation's cooldown limits the rate). Machines are placed one per
  // click, and wiring only reacts to clicks.
  if (!c.menu && action == Action::None && c.tool != Tool::Wiring &&
      (c.tool == Tool::None || c.tool == Tool::Knife || isPick(c.tool) ||
       isHatchet(c.tool) || c.tool == Tool::StormCarbine ||
       c.tool == Tool::AK47 || isWeapon(c.tool)))
    action = buttons & SDL_BUTTON_LMASK ? Action::Primary
             : (buttons & SDL_BUTTON_RMASK) && c.in.slot != Scrap &&
                     !isMachine(c.in.slot)
                 ? Action::Place
                 : Action::None;
  // The held tool changes what the generic actions mean.
  if (c.tool == Tool::Wiring && !c.atBench) {
    if (action == Action::Use)
      action = Action::WireUse;
    else if (action == Action::Rotate)
      action = Action::WireRotate;
    else if (action == Action::Place)
      action = Action::WireDisconnect;
  }
  if (c.tool != Tool::None && action == Action::Primary)
    action = primaryAction(c.tool);
  if (c.tool == Tool::Flask && action == Action::Place)
    action = Action::Pour; // scoop up or pour out water (water.cpp)
  if ((c.tool != Tool::None || c.in.slot == Air) && action == Action::Place)
    action = Action::None; // tools can't build
}
