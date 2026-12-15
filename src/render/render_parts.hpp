#pragma once
#include <functional>
// ===========================================================================
//  render_parts.hpp  —  how the renderer's .cpp files call each other
// ===========================================================================
//  Not used outside the renderer: client code includes render.hpp.
#include "render/gfx.hpp"
#include "render/render.hpp"

// --- chunks.cpp -------------------------------------------------------------
constexpr int ViewChunks = 4; // chunks drawn in each direction from the player

// Compile meshes for chunks near `center` and drop far or stale ones.
// `reset` throws away every mesh (used when a new world is loaded).
void updateChunks(World &w, ChunkKey center, bool reset);
void drawChunks();
void drawWater(); // water blocks, see-through: after everything solid

// --- scene.cpp --------------------------------------------------------------
void skyTraffic(Game &g, Player &p, int tick);   // airships and projectiles
void armour(Game &g, const Player &p, int tick); // tanks (scene.cpp)
void riverSurface(const World &w, const Player &p, int clock);
// The sea and marsh pools (terrain version 7): water wherever the ground
// dips below WaterLevel on a coast or in a marsh.
void seaSurface(const World &w, const Player &p, int clock);
void rainLines(const Player &p, int clock, double rain, bool snow);
void machinery(Game &g, Player &p);
void wires(World &w, const Player &p, int clock, bool editing);
void arcadeView(const Player &p, int clock, Tool tool); // held tool
// `heading` turns players aboard an airship with the ship.
void survivor(const std::string &name, const Player &b, int clock, Tool tool,
              bool local, double heading = 0);
// Where a machine's signal socket is drawn (wires attach there).
Point socketPoint(Cell p, bool output, int pin = -1);

// --- creatures.cpp ----------------------------------------------------------
void wildlife(Game &g, const Player &p, double clock);

// --- hud.cpp ----------------------------------------------------------------
// Everything the 3D pass worked out that the 2D overlay also needs.
struct HudView {
  Game &g;
  const Player &player;
  int width, height;
  bool help;
  bool minimap;
  int menu;
  const Hotbar &bar;
  const InventoryDrag &drag;
  bool atBench;
  Tool tool;
  bool titleView, front, cameraBlocked;
  const Player &eye; // camera position (differs from player in chase view)
  double yaw, pitch; // camera direction
  bool chase;        // airship chase camera
  std::string region;
  bool snow;
  double rain;
  bool found;             // is the crosshair on a block?
  Cell hit;               // ...and if so, which one
  bool robotPage = false; // inventory: the ROBOT tab (see ViewOptions)
  int robotRow = 0;
  unsigned avatar = 0;
  int speedShown = 0; // creative speed just changed (percent), or 0
};
void drawHud(const HudView &view);

// --- robot.cpp ---------------------------------------------------------------
// How a robot stands this frame. Angles are in degrees; index 0 of the arm
// arrays is the left arm, 1 the right.
struct RobotPose {
  double stride = 0;    // legs swing this far forward and back
  double breath = 0;    // chest rise, in metres
  double headPitch = 0; // nod up or down to follow the look direction
  double shoulder[2] = {0, 0}, elbow[2] = {8, 8};
  double rightRoll = 0; // right arm tilted out from the body
  int clock = 0;
  std::function<void()> hand; // draws what the right hand holds, if set
};
// Draws a robot standing at the origin and facing -z.
void robot(const Avatar &look, const RobotPose &pose);
// A slowly turning robot on the HUD, centred at (cx, cy), `size` pixels
// per metre.
void robotPreview(const Avatar &look, float cx, float cy, float size,
                  int clock);

// The OpenGL texture of block b (chunks.cpp); 0 if it has none (yet).
GLuint blockTexture(int b);

// --- textures.cpp
// ------------------------------------------------------------- Paints block
// b's 16x16 pixel-art texture as RGB bytes.
void paintBlockTexture(int b, unsigned char out[16 * 16 * 3]);

// --- retro.cpp
// ------------------------------------------------------------------ The
// low-resolution, dithered look: beginRetro() before the 3D view sets a small
// viewport; finishRetro() stretches it over the window.
void beginRetro(int width, int height);
void finishRetro(int width, int height);

// --- minimap.cpp
// -------------------------------------------------------------- The map in the
// corner: size x size pixels with its top-left at (left, top), centred on the
// player and pointing north up.
void drawMinimap(Game &g, const Player &p, double yaw, int left, int top,
                 int size);

// --- particles.cpp
// ------------------------------------------------------------ Debris, campfire
// smoke and sparks, pollen and fireflies (visual only).
void updateParticles(Game &g, const Player &eye);
void drawParticles();
