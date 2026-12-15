#pragma once
#include "world/world.hpp"
struct Atmosphere {
  float fog[4]{0, 0, 0, 1};
  double light, rain, day, dusk, flash;
  int time;
  Atmosphere(int tick, int solarTick, bool low, bool submerged);
  void draw() const;
  // Turns on OpenGL lighting for the world: a directional light from the
  // sun (or moon) plus a sky-coloured ambient light for the shadow side.
  // Call after the camera transform, since OpenGL fixes a light's
  // direction using the matrix that is current when it is set.
  void lightScene() const;
  // Reserve the first light for the sun.
  static constexpr int fireLights = 4;
  static void fireLight(int index, double x, double y, double z, int tick);
};
