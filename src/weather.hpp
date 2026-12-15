#pragma once
// ===========================================================================
//  weather.hpp  —  the day clock and the weather
// ===========================================================================
//  Weather is not simulated: it is a fixed function of the clock, so every
//  client works out the same rain from the tick number the server sends.
#include <algorithm>
#include <cmath>

// The simulation runs 60 ticks a second.
constexpr int TicksPerSecond = 60;
// Ticks in one day: a day lasts 20 minutes.
constexpr int dayTicks = 20 * 60 * TicksPerSecond;
// Ticks since tick `born`, allowing for the clock wrapping at midnight.
inline int age(int now, int born) { return (now - born + dayTicks) % dayTicks; }
inline double rainfall(int clock) {
  // Three fronts of different lengths across a twenty-minute day.
  double t = clock / 60.;
  auto front = [t](double peak, double span, double strength) {
    double v = std::clamp((span - std::abs(t - peak)) / 38., 0., 1.);
    return strength * v * v * (3 - 2 * v);
  };
  return front(155, 78, 1) + front(429, 56, .52) + front(876, 98, .96);
}
inline bool thunderstorm(int clock) { return rainfall(clock) > .86; }
inline const char *weatherName(int t) {
  if (thunderstorm(t))
    return "STORM";
  if (rainfall(t) > .06)
    return "RAIN";
  return std::cos(t * 6.283185307 / 72000) < -.2 ? "NIGHT" : "CLEAR";
}
