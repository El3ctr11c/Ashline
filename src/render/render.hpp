#pragma once
// ===========================================================================
//  render.hpp  —  the renderer's public interface, used by client.cpp
// ===========================================================================
//  Renderer files:
//    render.cpp        draw(): camera, sky and the order everything is drawn
//    chunks.cpp        terrain/building/plant meshes, cached per chunk
//    scene.cpp         moving 3D objects: airships, machines, wires, players
//    particles.cpp     debris, smoke, sparks, pollen, fireflies
//    minimap.cpp       the map in the corner
//    retro.cpp         low-resolution, dithered 3D view
//    textures.cpp      pixel-art block textures, painted by code
//    hud.cpp           2D overlay: meters, hotbar, inventory, wiring panel
//    gfx.cpp           shared helpers: colours, boxes, rectangles, text
//    creatures.cpp     deer and birds
//    sky.cpp           sky dome, sun, moon, clouds, fog colour
#include "client/hotbar.hpp"
#include "sim/game.hpp"

struct Frontend;

// What to show besides the world itself.
struct ViewOptions {
  bool help = false;                           // the controls panel (H)
  bool minimap = false;                        // the map in the corner (O)
  CameraView camera = CameraView::FirstPerson; // F7
  int menu = 0;           // highlighted item, or 0 when closed
  Tool tool = Tool::None; // what the player holds (changes HUD and view model)
  Hotbar bar;
  InventoryDrag drag;
  bool atBench = false;
  bool titleView = false; // the title screen backdrop: no HUD, no view model
  bool robotPage = false; // inventory: the ROBOT tab is open...
  int robotRow = 0;       // ...with this row highlighted...
  unsigned avatar = 0;    // ...editing this look
  int speedShown = 0;     // creative speed to show (percent), or 0
};

// Draws one frame for player `id` into a width x height window. `panel`,
// if not null, is a menu drawn instead of the HUD.
void draw(Game &g, std::string id, int width, int height,
          const ViewOptions &view, const Frontend *panel);

// F3: reduce rain and lightning effects.
void setWeather(bool low);
// Screen pixels per scene pixel for the retro look; 1 = off (retro.cpp).
void setPixelSize(int size);
