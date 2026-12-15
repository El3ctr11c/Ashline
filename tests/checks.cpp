#include "client/hotbar.hpp"
#include "sim/game.hpp"
#include "world/blockmesh.hpp"
#include "world/terrain.hpp"
#include <iostream>
#include <sstream>
using namespace std;
#define CHECK(x)                                                               \
  if (!(x))                                                                    \
  throw runtime_error(#x)
#include "save/worlds.hpp"
#include <filesystem>
#include <fstream>
int main() {
  for (int speed : {Input::minSpeed, 100, 235, Input::maxSpeed}) {
    World world;
    Player mover;
    mover.creative = true;
    mover.y = 55;
    mover.in.creativeSpeed = speed;
    mover.in.keys = Move::Forward | Move::Sprint | Move::Up;
    double start = mover.z;
    mover.step(world, {});
    CHECK(abs(start - mover.z - .124 * speed / 100.) < 1e-8);
    CHECK(abs(mover.y - 55 - .12 * speed / 100.) < 1e-8);
    mover.creative = false;
    mover.in.keys = Move::Forward;
    start = mover.z;
    mover.step(world, {});
    CHECK(abs(start - mover.z - .078) < 1e-8);
  }
  {
    // The fastest flight moves 2.5 m a tick, but in small steps: a wall
    // one block thick still stops it.
    World world;
    Player mover;
    mover.creative = true;
    mover.x = .5, mover.y = 55, mover.z = .5;
    mover.in.creativeSpeed = Input::maxSpeed;
    mover.in.keys = Move::Forward | Move::Sprint;
    for (int y = 54; y < 60; y++)
      for (int x = -2; x <= 2; x++)
        world.put({x, y, -1}, Concrete); // one jump of 2.5 m would clear it
    mover.step(world, {});
    CHECK(mover.z > 0); // stopped against it, not through it
    // - and + step through the speeds; the HUD shows them as multiples.
    CHECK(Input::stepSpeed(100, 1) == 150 && Input::stepSpeed(100, -1) == 75);
    CHECK(Input::stepSpeed(Input::maxSpeed, 1) == Input::maxSpeed);
    CHECK(Input::stepSpeed(Input::minSpeed, -1) == Input::minSpeed);
    CHECK(Input::stepSpeed(235, 1) == 300 && Input::stepSpeed(235, -1) == 200);
    CHECK(speedLabel(25) == "0.25X" && speedLabel(150) == "1.5X" &&
          speedLabel(2000) == "20X" && speedLabel(100) == "1X");
  }
  {
    Hotbar bar;
    bar.assign(0, item(Tool::Rifle));
    CHECK(bar.selected() == item(Tool::Rifle) && bar.slots[9] == Soil);
    bar.assign(9, Sequencer);
    CHECK(bar.slots[9] == Sequencer && bar.slots[0] == item(Tool::Rifle));
    std::stringstream saved;
    bar.write(saved);
    Hotbar restored;
    CHECK(restored.read(saved, false) && restored.slots == bar.slots);
    bar.assign(1, item(Tool::Nova));
    std::stringstream creative;
    bar.write(creative);
    CHECK(!restored.read(creative, false) && restored.slots[1] == Rock);
    creative.seekg(0);
    CHECK(restored.read(creative, true) && restored.slots == bar.slots);
    bar.assign(0, 0);
    bar.assign(1, 0);
    CHECK(!bar.selected() && pageFor(bar.inventorySelection(), false) >= 0);
    std::stringstream cleared;
    bar.write(cleared);
    CHECK(restored.read(cleared, false) && restored.slots == bar.slots);
    restored.assign(0, Log);
    CHECK(restored.selected() == Log && !restored.slots[2]);
    restored.assign(1, item(Tool::Knife));
    CHECK(restored.slots[1] == item(Tool::Knife) && !restored.slots[7]);
    std::stringstream invalid("1 1 1 1 1 1 1 1 1 1");
    CHECK(!bar.read(invalid, false));
    for (auto &page : catalog(true)) {
      CHECK(page.items.size() <= 2 * InventoryLayout::columns);
      for (int id : page.items) {
        CHECK(itemName(id)[0]);
        CHECK(id < 0 || isMaterial(id) || isMachine(id) ||
              placeableFromBag(id));
        // Creative adds only its weapons, and water to place (survival
        // players carry water in the flask).
        CHECK((pageFor(id, false) < 0) ==
              (isWeapon(toolFor(id)) || id == Water));
      }
    }
  }
  {
    World field;
    Player miner;
    miner.y = 19;
    miner.in.pitch = -.37;
    Cell target{0, 19, -2};
    auto hit = [&](Action action) {
      miner.in.action = action;
      miner.step(field, {});
    };
    field.put(target, Rock);
    hit(Action::IronPick);
    CHECK(!miner.mining.ticks && field.get(target) == Rock);
    for (auto t : {Tool::StonePick, Tool::IronPick, Tool::StoneHatchet,
                   Tool::IronHatchet})
      miner.tools |= 1u << int(t);
    hit(Action::Primary);
    CHECK(miner.mining.duration == 120);
    hit(Action::StonePick);
    CHECK(miner.mining.ticks == 1 && miner.mining.duration == 40);
    hit(Action::IronHatchet);
    CHECK(miner.mining.duration == 120);
    hit(Action::IronPick);
    CHECK(miner.mining.duration == 20);
    field.put(target, Redwood);
    hit(Action::IronPick);
    CHECK(miner.mining.ticks == 1 && miner.mining.duration == 90);
    hit(Action::StoneHatchet);
    CHECK(miner.mining.duration == 30);
    for (int i = 0; i < 15; ++i) {
      CHECK(field.get(target) == Redwood);
      hit(Action::IronHatchet);
    }
    CHECK(field.get(target) == Air && miner.bag[Redwood] == 1);
    miner.cooldown = 0;
    miner.creative = true;
    field.put(target, Rock);
    hit(Action::IronPick);
    CHECK(field.get(target) == Air && !miner.bag[Rock]);
  }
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
  CHECK(p.mining.ticks == 1 && !p.bag[Soil]);
  p.step(w, g.people); // release cancels progress
  CHECK(!p.mining.ticks);
  for (int i = 0; i < 24; ++i) {
    CHECK(w.get({0, 18, 0}) != Air);
    p.in.action = Action::Primary;
    p.step(w, g.people);
  }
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
  {
    // Items added after the original save format survive a round trip.
    Player carrier;
    carrier.bag[Sticks] = 5;
    carrier.bag[Coal] = 2;
    istringstream line(state("carrier", carrier));
    string id;
    Player back;
    CHECK(readState(line, id, back) && back.bag[Sticks] == 5 &&
          back.bag[Coal] == 2);
  }
  {
    // Building blocks are made from their recipe when none are carried,
    // and sticks on the ground are picked up.
    Game camp;
    Player &b = camp.people["builder"];
    b.x = 40.5;
    b.z = 40.5;
    b.y = camp.w.height(40, 40) + 1;
    Cell ground{40, int(b.y) - 1, 41};
    camp.w.put({40, ground[1] + 1, 41}, Sticks);
    b.in.pitch = -.9;
    b.in.yaw = 3.14159; // face +z
    Cell hit, before;
    CHECK(b.target(camp.w, hit, before) && camp.w.get(hit) == Sticks);
    b.in.action = Action::Primary;
    b.step(camp.w, camp.people);
    CHECK(b.bag[Sticks] == 2 && camp.w.get(hit) == Air);
    b.bag[Rock] = 1;
    b.in.slot = Cobble;
    b.cooldown = 0;
    b.in.action = Action::Place;
    CHECK(b.target(camp.w, hit, before) && !b.overlaps(before));
    b.step(camp.w, camp.people);
    CHECK(b.bag[Rock] == 0 && camp.w.get(before) == Cobble);
  }
  {
    // Deleting a saved world removes it from My Worlds, with its side files.
    auto root = std::filesystem::temp_directory_path() / "ashline-delete-test";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    auto world = nextWorld(root, 4242);
    {
      Game made;
      Store db(world.file, made, 4242);
    }
    std::ofstream(world.file + "-wal") << "x";
    CHECK(savedWorlds(root).size() == 1);
    CHECK(deleteWorld(world.file));
    CHECK(savedWorlds(root).empty() &&
          !std::filesystem::exists(world.file + "-wal"));
    CHECK(!deleteWorld(world.file)); // already gone
    std::filesystem::remove_all(root);
  }
  {
    // A robot's look survives packing, saving and sending; junk is tamed.
    Avatar look;
    look.pick = {1, 3, 2, 2, 2, 2};
    CHECK(Avatar::unpack(look.pack()).pick == look.pick);
    CHECK(Avatar().pack() == 0); // the default robot is all zeros
    CHECK(Avatar::unpack(0xffffff).pack() == 0); // out-of-range parts reset
    Player bot;
    bot.in.avatar = look.pack();
    istringstream line(state("bot", bot));
    string name;
    Player copy;
    CHECK(readState(line, name, copy) && copy.in.avatar == look.pack());
  }
  {
    // Cutting a tree's log fells the whole tree (terrain 9: taller pines).
    World forest;
    forest.richTerrain = forest.groves = forest.coasts = forest.climate =
        forest.tallPines = true;
    int h = forest.height(4, -5); // spawn always has a pine here
    int trunk = 0;
    while (forest.get({4, h + 1 + trunk, -5}) == Log)
      trunk++;
    CHECK(trunk >= 7 && trunk <= 9);
    CHECK(forest.get({4, h + trunk + 2, -5}) == PineLeaves); // the crown
    // Another tree nearby, to check it keeps its leaves.
    Cell other = noPin;
    for (int x = -30; x <= 30 && other == noPin; x++)
      for (int z = -30; z <= 30 && other == noPin; z++)
        if (abs(x - 4) + abs(z + 5) > 8 &&
            forest.get({x, forest.height(x, z) + 1, z}) == Log)
          other = {x, forest.height(x, z) + 1, z};
    CHECK(other != noPin);
    int otherLeaves = 0;
    for (int dy = 0; dy < 14; dy++)
      otherLeaves +=
          forest.get({other[0] + 1, other[1] + dy, other[2]}) == PineLeaves;
    CHECK(forest.fellTree({4, h + 1, -5}) == trunk);
    for (int y = h + 1; y < h + trunk + 4; y++)
      for (int dx = -2; dx <= 2; dx++)
        for (int dz = -2; dz <= 2; dz++) {
          if (abs(dx) + abs(dz) > 2)
            continue; // the corners may hold a neighbouring pine's boughs
          int b = forest.get({4 + dx, y, -5 + dz});
          CHECK(b != Log && b != PineLeaves);
        }
    int stillThere = 0;
    for (int dy = 0; dy < 14; dy++)
      stillThere +=
          forest.get({other[0] + 1, other[1] + dy, other[2]}) == PineLeaves;
    CHECK(stillThere == otherLeaves && otherLeaves > 0);
    // Logs a player built with are not a tree: only the one you hit goes.
    Cell wall{10, h + 30, 10};
    for (int dy = 0; dy < 3; dy++)
      forest.put({wall[0], wall[1] + dy, wall[2]}, Log);
    CHECK(forest.fellTree(wall) == 1 &&
          forest.get({wall[0], wall[1] + 1, wall[2]}) == Log);
  }
  {
    // Custom maps: export a world, list it, and start a new world from it.
    auto root = std::filesystem::temp_directory_path() / "ashline-map-test";
    std::filesystem::remove_all(root);
    auto worlds = root / "worlds", maps = root / "maps";
    auto made = nextWorld(worlds, 4343);
    string mapFile;
    {
      Game g;
      Store db(made.file, g, 4343);
      auto &maker = g.people["maker"];
      maker = db.load("maker");
      maker.bag[Rock] = 50;
      g.w.put({3, 40, 3}, Brick); // something built
      db.save(g);
      mapFile = nextMapFile(maps);
      db.exportMap(mapFile, {12.5, 30, -7.5});
    }
    std::filesystem::rename(mapFile, maps / "castle_run.ashmap");
    auto listed = savedMaps(maps);
    CHECK(listed.size() == 1 && listed[0].name == "CASTLE RUN" &&
          listed[0].seed == 4343);
    auto personal = root / "personal";
    auto bundled = savedMaps(personal, maps);
    CHECK(bundled.size() == 1 && bundled[0].bundled);
    std::filesystem::create_directories(personal);
    std::filesystem::copy_file(listed[0].file, personal / "castle_run.ashmap");
    std::filesystem::copy_file(listed[0].file, personal / "other.ashmap");
    auto merged = savedMaps(personal, maps);
    CHECK(merged.size() == 2 && merged[0].bundled && !merged[1].bundled);
    string started = worldFromMap(bundled[0].file, worlds);
    CHECK(std::filesystem::exists(listed[0].file)); // the map stays
    {
      Game g;
      Store db(started, g, 1);
      CHECK(g.w.seed == 4343 && g.w.get({3, 40, 3}) == Brick);
      CHECK(g.w.spawn == (Point{12.5, 30, -7.5}));
      Player maker = db.load("maker"); // characters are not in the map
      CHECK(maker.bag[Rock] == 0 && maker.x == 12.5 && maker.z == -7.5);
    }
    std::filesystem::remove_all(root);
  }
  cout << "Simulation passed\n";
}
