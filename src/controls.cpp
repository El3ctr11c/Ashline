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
#include "client.hpp"
#include "effects.hpp"
#include "music.hpp"
#include "render.hpp"
using namespace std;

void toggleReducedWeather() {
  static bool low = false;
  setWeather(low = !low);
}

// Arrow keys inside the inventory: move through the three machine pages
// (Generator..Crate, Solar..Lamp, Door..Bench).
static int moveInventoryCursor(int menu, SDL_Keycode k) {
  if (k == SDLK_UP)
    return menu == Solar ? Crate : menu == Generator ? Count - 1 : menu - 1;
  if (k == SDLK_DOWN)
    return menu == Crate ? Solar : menu == Count - 1 ? Generator : menu + 1;
  if (k == SDLK_RIGHT)
    return menu < Solar ? Solar : menu < Door ? Door : Generator;
  if (k == SDLK_LEFT)
    return menu < Solar ? Door : menu < Door ? Generator : Solar;
  return menu;
}

void handleEvent(const SDL_Event &e, ClientState &c, Game &g, Music &music,
                 Effects &effects, Store *db) {
  Input &in = c.in;
  int &menu = c.menu;
  Tool &tool = c.tool;
  if (e.type == SDL_EVENT_QUIT)
    c.running = false;
  // Mouse look and clicks are ignored while the inventory is open.
  if (!menu && e.type == SDL_EVENT_MOUSE_MOTION) {
    in.yaw = remainder(in.yaw + e.motion.xrel * .0028, 6.283185);
    in.pitch = clamp(in.pitch - e.motion.yrel * .0028, -1.55, 1.55);
  }
  if (!menu && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
    in.action = e.button.button == SDL_BUTTON_LEFT    ? Action::Primary
                : e.button.button == SDL_BUTTON_RIGHT ? Action::Place
                                                      : Action::None;
  if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat)
    return;
  auto k = e.key.key;
  bool piloting = c.ready && g.people.at(c.id).helm >= 0;

  // --- Keys that work outside the inventory and end handling --------------
  if (!menu && (k == SDLK_L || (k == SDLK_ESCAPE && tool == Tool::Wiring))) {
    tool = tool == Tool::Wiring ? Tool::None : Tool::Wiring;
    in.action = Action::WireCancel;
    return;
  }
  if (!menu && k == SDLK_F1 && piloting) {
    g.w.chase = !g.w.chase; // switch cockpit / chase camera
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

  // --- Client-only settings -------------------------------------------------
  if (k == SDLK_F3)
    toggleReducedWeather();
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

  // --- Inventory screen -----------------------------------------------------
  if (k == SDLK_I || k == SDLK_TAB) {
    effects.cue(Cue::Click);
    tool = Tool::None;
    menu = menu ? 0 : isMachine(in.slot) ? in.slot : Generator;
    in.action = Action::None;
    return;
  }
  if (menu) {
    menu = moveInventoryCursor(menu, k);
    if (k == SDLK_RETURN) { // equip the highlighted machine
      in.slot = menu;
      menu = 0;
    }
    if (k == SDLK_ESCAPE)
      menu = 0;
    return;
  }

  // --- Tools ----------------------------------------------------------------
  if (k >= SDLK_1 && k <= SDLK_9)
    tool = Tool::None;
  if (k == SDLK_K)
    tool = Tool::Knife;
  if (c.ready && g.people.at(c.id).creative) {
    if (k == SDLK_0)
      tool = tool == Tool::CometRocket ? Tool::EmberRocket : Tool::CometRocket;
    if (k == SDLK_Z)
      tool = Tool::Pulse;
    if (k == SDLK_X)
      tool = Tool::Nova;
    if (k == SDLK_V)
      tool = Tool::BlastOrb;
  }

  // --- Hotbar: 1-7 basic blocks, 8 ingot, 9 plate ---------------------------
  if (k >= SDLK_1 && k <= SDLK_7)
    in.slot = k == SDLK_7 ? Sand : k - SDLK_0;
  if (k == SDLK_8)
    in.slot = Ingot;
  if (k == SDLK_9)
    in.slot = Plate;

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
  if (k == SDLK_ESCAPE)
    c.running = false; // save and quit
  if (k == SDLK_H)
    c.help = !c.help;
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

void prepareTickAction(ClientState &c, SDL_MouseButtonFlags buttons) {
  Action &action = c.in.action;
  // Holding a mouse button repeats mining/building every tick (the
  // simulation's cooldown limits the rate). Machines are placed one per
  // click, and wiring only reacts to clicks.
  if (!c.menu && action == Action::None && c.tool != Tool::Wiring)
    action = buttons & SDL_BUTTON_LMASK ? Action::Primary
             : (buttons & SDL_BUTTON_RMASK) && !isMachine(c.in.slot)
                 ? Action::Place
                 : Action::None;
  // The held tool changes what the generic actions mean.
  if (c.tool == Tool::Wiring) {
    if (action == Action::Use)
      action = Action::WireUse;
    else if (action == Action::Rotate)
      action = Action::WireRotate;
    else if (action == Action::Place)
      action = Action::WireDisconnect;
  }
  if (c.tool != Tool::None && action == Action::Primary)
    action = primaryAction(c.tool);
  if (c.tool != Tool::None && action == Action::Place)
    action = Action::None; // tools can't build
}
