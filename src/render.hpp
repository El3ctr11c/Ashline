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
#include "game.hpp"

struct Frontend;

// What to show besides the world itself.
struct ViewOptions {
  bool help = false;        // the controls panel (H)
  bool minimap = false;     // the map in the corner (O)
  bool thirdPerson = false; // camera behind the player (F7)
  int menu = 0;             // 0, or the machine selected in the open inventory
  Tool tool = Tool::None; // what the player holds (changes HUD and view model)
  bool titleView = false; // the title screen backdrop: no HUD, no view model
};

// Draws one frame for player `id` into a width x height window. `panel`,
// if not null, is a menu drawn instead of the HUD.
void draw(Game &g, std::string id, int width, int height,
          const ViewOptions &view, const Frontend *panel);

// Everything the player can build, in the inventory's tabs (hud.cpp).
struct BuildPage {
  const char *name;
  std::vector<int> items; // block ids
};
const std::vector<BuildPage> &buildCatalog();

// F3: reduce rain and lightning effects.
void setWeather(bool low);
// Screen pixels per scene pixel for the retro look; 1 = off (retro.cpp).
void setPixelSize(int size);
