#pragma once
#include "world.hpp"
struct Atmosphere {
  float fog[4]{0, 0, 0, 1};
  double light, rain, day, dusk, flash;
  int time;
  Atmosphere(int tick, bool low, bool submerged);
  void draw() const;
};
