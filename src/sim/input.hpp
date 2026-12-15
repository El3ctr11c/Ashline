#pragma once
#include "sim/avatar.hpp"
#include <string>
// ===========================================================================
//  input.hpp  —  what a player can ask the simulation to do
// ===========================================================================
//
//  The client never changes the world directly. Each simulation tick (60 per
//  second) it sends one Input: which movement keys are held, where the
//  player is looking, and at most one Action. The simulation (Player::step
//  in world.cpp) decides whether the action is allowed and what happens.
//  In multiplayer, Input is exactly what travels to the server, which is
//  why cheating clients can't simply edit the world.
//
//  Over the network an Input is sent as plain text:
//      "<keys> <yaw> <pitch> <action> <slot>\n"
//  so every Action keeps a fixed number. Never renumber them; only append.
// ===========================================================================

// Movement keys held during a tick, combined as bit flags with `|`.
// Example: walking forward while sprinting is Move::Forward | Move::Sprint.
namespace Move {
constexpr int Forward = 1; // W
constexpr int Back = 2;    // S
constexpr int Left = 4;    // A
constexpr int Right = 8;   // D
constexpr int Up = 16;     // Space: jump, swim up, fly up, raise airship
constexpr int Sprint = 32; // Shift
constexpr int Down = 64;   // Ctrl: swim down, fly down, lower airship
constexpr int Walking = Forward | Back | Left | Right;
constexpr int All = 127; // every valid bit; the server rejects anything else
} // namespace Move

// One-shot requests. `enum class` (unlike a plain C enum) keeps these names
// out of the global scope and refuses silent conversion to int, so an
// Action can't be mixed up with a block id or a slot number by accident.
// Convert explicitly with int(action) or Action(number) where needed.
enum class Action : int {
  None = 0,

  // Basic hands (left/right mouse and letter keys).
  Primary = 1,         // LMB: mine terrain, dismantle a machine
  Place = 2,           // RMB: place the selected block or machine
  CraftPlanks = 3,     // C: 1 log -> 4 planks
  CraftBricks = 4,     // B: 2 rock -> 2 bricks
  Use = 5,             // E: harvest, drink, open doors, load machines
  EatBerries = 6,      // F
  Drink = 7,           // R: drink from the flask
  Plant = 8,           // G: plant a seed (uses one seed and one water)
  BuildPump = 9,       // P: build a water pump (4 rock + 2 iron)
  Take = 10,           // T: take the output out of a machine
  Rotate = 11,         // Q: rotate a machine, change gate type
  ToggleCreative = 12, // F2

  // Creative-mode weapons (fired with LMB while the tool is held).
  FirePulse = 13,
  FireNova = 14,
  FireBlastOrb = 15,

  // Wiring mode. Wires carry on/off signals between machines.
  WireConnect = 16,    // LMB: pick an output, then click an input
  WireDisconnect = 17, // RMB: remove the last wire into this input
  WireCancel = 18,     // Drop the held lead
  WireUse = 19,        // E: toggle a switch or sequencer bit
  WireRotate = 20,     // Q: step a sequencer or change gate type

  // Hunting and cooking.
  Knife = 21,       // LMB with the knife: hunt, then harvest meat
  CometRocket = 22, // creative rockets that dig on impact
  EmberRocket = 23,
  Cook = 24,    // Y: 1 meat + 1 log -> 1 meal
  EatMeal = 25, // U

  // Airships.
  Helm = 26,     // F4: board the nearest airship, or leave it
  DropBomb = 27, // F6: Sky Front supply drop (raids only)

  Rifle = 28,
  Spear = 29,
  Craft = 30, // slot carries the selected bench recipe for this tick
  Sword = 31,
  StoneSword,
  StonePick,
  IronPick,
  StoneHatchet,
  IronHatchet,
  SparkPistol,
  StormCarbine,
  AK47,
  Pour,       // RMB with the flask: scoop up water, or pour it out
  Last = Pour // keep equal to the highest action above
};

inline bool validAction(int n) { return n >= 0 && n <= int(Action::Last); }

// What the player holds in their hands. This lives only on the client: it
// changes what the mouse buttons send, and what the HUD and the first-person
// view model show. The simulation only ever sees the resulting Action.
inline constexpr double RifleRange = 32., SpearRange = 5.;

enum class CameraView { FirstPerson, Behind, Front };

enum class Tool {
  None, // bare hands: mine and build
  Wiring,
  Knife,
  Rifle,
  Spear,
  Pulse,
  Nova,
  BlastOrb,
  CometRocket,
  EmberRocket,
  Berries,
  Flask,
  Seeds,
  Meat,
  Meal,
  PumpPlan,
  Sword,
  StoneSword,
  StonePick,
  IronPick,
  StoneHatchet,
  IronHatchet,
  SparkPistol,
  StormCarbine,
  AK47,
};
constexpr bool frontGun(Tool t) {
  return t == Tool::SparkPistol || t == Tool::StormCarbine || t == Tool::AK47;
}
constexpr double gunRange(Tool t) {
  return t == Tool::SparkPistol    ? 18
         : t == Tool::StormCarbine ? 26
                                   : RifleRange;
}
constexpr bool isPick(Tool t) {
  return t == Tool::StonePick || t == Tool::IronPick;
}
constexpr bool isHatchet(Tool t) {
  return t == Tool::StoneHatchet || t == Tool::IronHatchet;
}
constexpr bool isSword(Tool t) {
  return t == Tool::Sword || t == Tool::StoneSword;
}
constexpr bool isStoneTool(Tool t) {
  return t == Tool::StonePick || t == Tool::StoneHatchet ||
         t == Tool::StoneSword;
}

// Negative recipe IDs distinguish tools from blocks in the crafting menu.
constexpr int item(Tool t) { return -int(t); }
constexpr Tool toolFor(int id) { return id < 0 ? Tool(-id) : Tool::None; }
constexpr bool benchTool(int id) {
  return id == item(Tool::Knife) || id == item(Tool::Spear) ||
         id == item(Tool::Rifle) || id == item(Tool::Wiring) ||
         (id <= item(Tool::Sword) && id >= item(Tool::AK47));
}

// The action a left click sends while holding `tool`.
inline Action primaryAction(Tool tool) {
  switch (tool) {
  case Tool::AK47:
    return Action::AK47;
  case Tool::SparkPistol:
    return Action::SparkPistol;
  case Tool::StormCarbine:
    return Action::StormCarbine;
  case Tool::Wiring:
    return Action::WireConnect;
  case Tool::StoneSword:
    return Action::StoneSword;
  case Tool::StonePick:
    return Action::StonePick;
  case Tool::IronPick:
    return Action::IronPick;
  case Tool::StoneHatchet:
    return Action::StoneHatchet;
  case Tool::IronHatchet:
    return Action::IronHatchet;
  case Tool::Sword:
    return Action::Sword;
  case Tool::Spear:
    return Action::Spear;
  case Tool::Rifle:
    return Action::Rifle;
  case Tool::Knife:
    return Action::Knife;
  case Tool::Pulse:
    return Action::FirePulse;
  case Tool::Nova:
    return Action::FireNova;
  case Tool::BlastOrb:
    return Action::FireBlastOrb;
  case Tool::CometRocket:
    return Action::CometRocket;
  case Tool::EmberRocket:
    return Action::EmberRocket;
  case Tool::Berries:
    return Action::EatBerries;
  case Tool::Flask:
    return Action::Drink;
  case Tool::Seeds:
    return Action::Plant;
  case Tool::Meat:
    return Action::Cook;
  case Tool::Meal:
    return Action::EatMeal;
  case Tool::PumpPlan:
    return Action::BuildPump;
  case Tool::None:
    break;
  }
  return Action::Primary;
}

// Creative weapons are the tools that fire a projectile or blast.
inline bool isWeapon(Tool tool) {
  return tool == Tool::Pulse || tool == Tool::Nova || tool == Tool::BlastOrb ||
         tool == Tool::CometRocket || tool == Tool::EmberRocket;
}

// A creative speed for display: 25 -> "0.25X", 150 -> "1.5X", 2000 -> "20X".
inline std::string speedLabel(int percent) {
  std::string whole = std::to_string(percent / 100),
              part = std::to_string(percent % 100 + 100).substr(1);
  while (!part.empty() && part.back() == '0')
    part.pop_back();
  return whole + (part.empty() ? "" : "." + part) + "X";
}

// Everything the client sends for one tick.
struct Input {
  static constexpr int minSpeed = 25, maxSpeed = 2000;
  // The creative speeds - and + step through (percent of normal).
  static constexpr int speedSteps[] = {25,  50,  75,  100,  150,  200,
                                       300, 500, 750, 1000, 1500, 2000};
  // The next step up (direction 1) or down (-1) from `speed`.
  static int stepSpeed(int speed, int direction) {
    if (direction > 0) {
      for (int s : speedSteps)
        if (s > speed)
          return s;
      return maxSpeed;
    }
    int below = minSpeed;
    for (int s : speedSteps)
      if (s < speed)
        below = s;
    return below;
  }
  int keys = 0;              // Move:: bits
  double yaw = 0, pitch = 0; // look direction in radians
  Action action = Action::None;
  int slot = 1;            // selected block, or recipe ID for Action::Craft
  int creativeSpeed = 100; // percent of normal free movement
  unsigned avatar = 0;     // how this player's robot looks (Avatar::pack)
};
