#include "blockmesh.hpp"
#include "game.hpp"
#include "terrain.hpp"
#include <iostream>
using namespace std;
#define CHECK(x)                                                               \
  if (!(x))                                                                    \
  throw runtime_error(#x)
int main() {
  Game g;
  auto &w = g.w;
  CHECK(chunkCoord(-1) == -1 && chunkCoord(-16) == -1 && chunkCoord(-17) == -2);
  CHECK(w.generate({-1, 0}) == w.generate({-1, 0}));
  {
    World field;
    field.put({0, 18, 0}, Air);
    CHECK(field.staleChunks.contains(ChunkKey{-1, -1}));
    CHECK(density(field, {.5, 18.5, .5}) < 0);
    CHECK(density(field, {.5, 17.5, .5}) > 0);
    // Verify actual shared edges and agreement between the collision field
    // and triangle interiors, even after excavating at a chunk corner.
    auto seam = [&](int k) {
      set<array<int, 2>> points;
      for (auto &t : surface(field, {k, 0})) {
        Point mid{};
        for (auto v : {t.a, t.b, t.c}) {
          for (int i = 0; i < 3; i++)
            mid[i] += v[i] / 3;
          if (v[0] == .5)
            points.insert({int(round(v[1] * 1e5)), int(round(v[2] * 1e5))});
        }
        CHECK(abs(density(field, mid)) < 1e-7);
      }
      return points;
    };
    auto left = seam(-1), right = seam(0);
    CHECK(!left.empty() && left == right);
    Player walker;
    walker.y = 19;
    walker.x = -1.5;
    walker.in.keys = Move::Right;
    bool partial = false;
    for (int i = 0; i < 52; i++) {
      walker.step(field, {});
      if (walker.y < 18.95 && walker.y > 18.05)
        partial = true;
    }
    CHECK(partial && walker.x > 2.4 && abs(walker.y - 19) < .001);
  }
  Player &p = g.people["test"];
  p.y = 19;
  p.in.pitch = -1.55;
  p.in.action = Action::Primary;
  p.step(w, g.people);
  CHECK(p.bag[Soil] == 1 && w.get({0, 18, 0}) == Air);
  for (int i = 0; i < 30; i++)
    p.step(w, g.people);
  CHECK(p.y == 18);
  p.in.action = Action::Place;
  p.step(w, g.people);
  CHECK(p.bag[Soil] == 1);
  p.y = 19.4;
  p.cooldown = 0;
  p.in.action = Action::Place;
  p.step(w, g.people);
  CHECK(p.bag[Soil] == 0 && w.get({0, 18, 0}) == Soil);
  p.bag[Log] = 1;
  p.in.action = Action::CraftPlanks;
  p.cooldown = 0;
  p.step(w, g.people);
  CHECK(p.bag[Plank] == 4 && !p.bag[Log]);
  w.put({-1, 55, 0}, Plank);
  w.put({0, 55, 0}, Plank);
  int faces = 0;
  for (auto &q : mesh(w, {0, 0}))
    if (q.block == Plank)
      faces++;
  CHECK(faces == 5);
  w.put({1, 55, 0}, Plank);
  faces = 0;
  for (auto &q : mesh(w, {0, 0}))
    if (q.block == Plank)
      faces++;
  CHECK(faces == 5);
  {
    Store db(":memory:", g, 73);
    db.save(g);
    CHECK(db.load("test").bag[Plank] == 4);
  }
  cout << "Simulation passed\n";
}
