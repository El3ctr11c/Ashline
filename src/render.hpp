#pragma once
// ===========================================================================
//  render.hpp  —  the renderer's public interface, used by client.cpp
// ===========================================================================
//  Renderer files:
//    render.cpp        draw(): camera, sky and the order everything is drawn
//    chunks.cpp        terrain/building/plant meshes, cached per chunk
//    scene.cpp         moving 3D objects: airships, machines, wires, players
//    particles.cpp     debris, smoke, sparks, pollen, fireflies
//    hud.cpp           2D overlay: meters, hotbar, inventory, wiring panel
//    gfx.cpp           shared helpers: colours, boxes, rectangles, text
//    creatures.cpp     deer and birds
//    sky.cpp           sky dome, sun, moon, clouds, fog colour
#include "game.hpp"

struct Frontend;

// Draws one frame for player `id` into a width x height window.
//   help      show the controls panel
//   menu      0, or the machine selected in the open inventory
//   tool      what the player holds (changes HUD and view model)
//   titleView the title screen backdrop: no HUD, no view model
//   panel     if not null, a menu drawn instead of the HUD
void draw(Game &g, std::string id, int width, int height, bool help, int menu,
          Tool tool, bool titleView, const Frontend *panel);

// Everything the player can build, in the inventory's tabs (hud.cpp).
struct BuildPage {
  const char *name;
  std::vector<int> items; // block ids
};
const std::vector<BuildPage> &buildCatalog();

// F3: reduce rain and lightning effects.
void setWeather(bool low);
