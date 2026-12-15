#pragma once
#include "sim/game.hpp"
std::string fleetState(const World &w);
bool readFleet(std::istream &in, World &w);
// Tanks that have been used (tank.cpp), for saves and the "K" message.
std::string tankState(const World &w);
bool readTanks(std::istream &in, World &w);
