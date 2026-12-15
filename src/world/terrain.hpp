#pragma once
// ===========================================================================
//  terrain.hpp  —  smooth natural terrain over a block grid
// ===========================================================================
//
//  Ashline uses the same hybrid idea as 7 Days to Die:
//
//    * The world is stored as 1 m cells (World::get / World::put). Saving,
//      networking, mining and building all work on whole cells.
//    * Built blocks (planks, bricks, machines) are drawn as cubes by mesh()
//      in world.cpp, so walls stay straight and grid-snapped.
//    * Natural blocks (soil, rock, sand, ore) are drawn as one continuous
//      surface, so hills slope and dug holes look carved, not stair-stepped.
//
//  How the smooth surface is made:
//
//    1. density() turns the cells into a signed field. Each cell centre gets
//       one value (> 0 inside the ground, < 0 in the air) and values are
//       blended linearly in between.
//    2. surface() finds where that field crosses zero and emits triangles
//       ("isosurface extraction", here with marching tetrahedra).
//
//  Physics asks density() "is this point inside the ground?", and the
//  renderer draws surface(). Both read the same field, so the player walks
//  on exactly the surface that is on screen.
// ===========================================================================
#include "world/world.hpp"

// Signed distance-like value at world point p: > 0 solid, <= 0 air.
// If `solid` / `empty` are given they receive the solid and empty cells
// with the most influence on p. A mining ray uses them to pick the cell to
// remove and the cell to build into.
double density(World &w, Point p, Cell *solid = nullptr, Cell *empty = nullptr);

struct Triangle {
  Point a, b, c; // counter-clockwise when seen from the air side
  int material;  // block id used to texture the triangle
};

// Natural terrain triangles for one chunk.
std::vector<Triangle> surface(World &w, ChunkKey chunk);
