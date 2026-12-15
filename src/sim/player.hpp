#pragma once
// ===========================================================================
//  player.hpp  —  a person in the world
// ===========================================================================
#include "world/world.hpp"
#include <algorithm>
#include <map>
#include <string>

// A person in the world. Online, the server owns every Player and sends
// copies to clients; offline the client simulates its own (client.cpp).
// The functions are spread over several files by system, noted below.
struct Player {
  // --- Body and movement (player.cpp) ------------------------------------
  double x = .5, y = 0, z = .5; // feet position
  double vy = 0;                // vertical speed, metres per tick
  bool sprint = false, creative = false;
  Input in;          // this tick's keys, look direction and action
  struct Mining {
    Cell target{};
    int block = Air;
    Tool tool = Tool::None;
    int ticks = 0, duration = 0;
  } mining;
  int cooldown = 0;  // ticks until the next mine/place is allowed
  Cell turret = noPin; // transient control of a placed turret
  bool operatingTurret() const { return turret != noPin; }
  void turretView() {
    x = turret[0] + .5;
    y = turret[1];
    z = turret[2] + .5;
    in.pitch = std::clamp(in.pitch, -.58, 1.45);
  }
  int toolDelay = 0; // ticks until the next weapon shot
  Cell feet() const {
    return {(int)std::floor(x), (int)std::floor(y), (int)std::floor(z)};
  }
  // One simulation tick: move, then perform in.action.
  void step(World &w, const std::map<std::string, Player> &people);
  bool overlaps(Cell p) const;  // does the player's box touch cell p?
  bool blocked(World &w) const; // is the player inside something solid?
  // The block the player is looking at, and the free cell in front of it.
  bool target(World &w, Cell &hit, Cell &before, double reach = 5) const;

  // --- Survival (survival.cpp, field.cpp) ---------------------------------
  double health = 100, food = 78, water = 72, energy = 100;
  int meat = 0, meals = 0;
  int berries = 1, seeds = 2, flask = 2, deaths = 0;
  int rest = 0;                 // ticks before stamina starts to recover
  int notice = 0;               // ticks left to show a HUD notice
  std::array<int, Count> bag{}; // how many of each block the player carries
  void metabolism();
  void respawn(World &w);
  void survivalAction(World &w, Action action, Cell hit,
                      const std::map<std::string, Player> &people);
  Walker *findWalker(World &w, double range, bool wreck = false) const;
  bool hitWalker(World &w, double range, int damage) const;
  void updateWalkers(World &w);
  int salvageNotice = 0;
  bool findAnimal(World &w, double range, Animal &out) const;
  bool punch(World &w); // bare hands: hit the animal in front (field.cpp)
  void butcher(World &w, const Animal &carcass);
  Tool shotTool = Tool::None;
  void shotMark(World &w, Cell hit, double radius) const;
  void fieldShot(World &w, double reach, int damage, int delay,
                 bool mounted = false);
  void fieldAction(World &w, Action action);

  // --- Machines and wiring (factory.cpp, wiring.cpp) ----------------------
  Cell lead = noPin;  // wire being dragged from this output, or noPin
  int feedback = 0;   // wiring-mode message code for the HUD
  unsigned tools = 0; // permanent Survival unlocks, one bit per crafted tool
  bool hasTool(Tool t) const {
    return creative || !benchTool(item(t)) || (tools & (1u << int(t)));
  }
  bool facingBench(World &w) const;
  bool craft(World &w, int id);
  bool affordable(int type) const; // can the player pay for machine `type`?
  void operateMachine(World &w, Cell p, Action action);
  void wiringAction(World &w, Action action);
  int gatePin(Cell gate) const;

  // --- Airships (flight.cpp, airship.hpp) --------------------------------
  // Aboard, `deck` is where the player stands in the ship's own coordinates
  // and in.yaw is relative to the ship's heading; x, y, z follow from them
  // (placeAboard). station is -1 while walking about the deck, 0 at the
  // helm, 1 to 4 at a cannon.
  int aboard = -1; // index of the airship the player is on, or -1
  int station = -1;
  Point deck{};
  bool piloting() const { return aboard >= 0 && station == 0; }
  bool gunning() const { return aboard >= 0 && station > 0; }
  int nearbyShip(const World &w) const; // one to board from below, or -1
  void placeAboard(const World &w);     // x, y, z from the ship and deck
  void disembark(World &w);
  // Not aboard, but standing on or inside a ship's deck (jumped or flew
  // onto it, or the ship flew into us): go aboard right there.
  bool stepOntoDeck(World &w);
  // What E would do aboard, for the HUD: a station number (0 to 4), or
  // -2 - a Deck::Fitting (generator, batteries, repairs), or -1 for nothing.
  int deckUse() const;

  // --- Tanks (tank.cpp, tank.hpp) ------------------------------------------
  // In a tank the player is hidden inside it, at its position, and in.yaw
  // is the turret's direction relative to the hull.
  bool inTank = false;
  Cell driving{};           // which tank (World::tanks)
  bool enterTank(World &w); // E beside a tank: climb in (or repair a wreck)
  void leaveTank(World &w);
  // The tank E would act on from here, if any (for the HUD too).
  bool tankInReach(const World &w, BattleTank &out) const;

  // --- Creative weapons (sandbox.cpp) -------------------------------------
  void weaponAction(World &w, Action weapon);
  void pour(World &w); // the flask: scoop up or pour out water (water.cpp)

  // --- Effects ------------------------------------------------------------
  Cue fx = Cue::None; // last effect this player caused...
  int serial = 0;     // ...bumped each time, so clients can spot new ones
  Cell impact{};      // ...and where it happened
  void emit(Cue cue, Cell point) {
    fx = cue;
    impact = point;
    serial = (serial + 1) % 1000000;
  }

private:
  // The parts of step(), in the order it runs them (player.cpp).
  void toggleCreative(World &w);
  void walk(World &w);
  void slide(World &w, double &axis, double delta);
  void flyFreely(World &w);
  bool fallOrSwim(World &w);
  void act(World &w, Action a, const std::map<std::string, Player> &people);
  bool useInventory(Action a);
  void breakInstantly(World &w, Cell p);
  void mine(World &w, Cell p, int b);
  void toggleDoor(World &w, Cell p,
                  const std::map<std::string, Player> &people);
  void place(World &w, Cell q, int slot,
             const std::map<std::string, Player> &people);
  // Aboard an airship (flight.cpp).
  bool crew(World &w, const std::map<std::string, Player> &people);
  void walkDeck();
  void steer(World &w);
  void fireCannon(World &w, const std::map<std::string, Player> &people);
  void useDeck(World &w, const std::map<std::string, Player> &people);
  bool driveTank(World &w, const std::map<std::string, Player> &people);
};
