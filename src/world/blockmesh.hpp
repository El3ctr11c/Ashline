#pragma once
// ===========================================================================
//  blockmesh.hpp  —  the faces of building blocks, for drawing
// ===========================================================================
//  Natural ground is drawn as a smooth surface (terrain.hpp). Everything
//  else (bricks, planks, machines) is a grid-snapped cube, meshed here.
#include "world/world.hpp"
#include <vector>

// A rectangle on the side of a box-shaped region: corners are origin,
// origin + u, origin + u + v and origin + v. `side` is axis * 2 + (facing +).
struct Quad {
  Cell origin, u, v;
  int block, side;
};
// Faces of manufactured blocks (bricks, planks, machines) in one chunk.
std::vector<Quad> mesh(World &w, ChunkKey k);
