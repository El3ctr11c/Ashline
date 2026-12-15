#include "sim/game.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
using namespace std;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
int main() {
  {
    Game game;
    Store db(":memory:", game, 105, true);
    auto &world = game.w;
    auto &maker = game.people["operator"];
    maker.y = 19;
    maker.in.pitch = -.37;
    auto step = [&](Action a) {
      maker.in.action = a;
      maker.step(world, game.people);
    };
    for (auto t : {Tool::SparkPistol, Tool::StormCarbine, Tool::AK47}) {
      step(primaryAction(t));
      CHECK(!maker.toolDelay);
    }
    maker.bag[Scrap] = 25;
    maker.bag[Plate] = 5;
    maker.bag[Ingot] = 2;
    maker.bag[Copper] = 1;
    maker.in.slot = GunTurret;
    step(Action::Place);
    CHECK(world.machines.empty());
    Cell bench{0, 19, -2};
    world.put(bench, Bench);
    for (auto t : {Tool::SparkPistol, Tool::StormCarbine, Tool::AK47}) {
      CHECK(maker.craft(world, item(t)));
      CHECK(maker.hasTool(t) && !maker.craft(world, item(t)));
    }
    CHECK(maker.craft(world, GunTurret));
    CHECK(!maker.bag[Scrap] && !maker.bag[Plate] && !maker.bag[Copper] &&
          !maker.bag[Ingot]);
    db.save(game);
    auto saved = db.load("operator");
    CHECK(saved.tools == maker.tools && saved.bag[GunTurret] == 1);
    world.put(bench, Air);
    maker.cooldown = 0;
    maker.in.pitch = -.66;
    step(Action::Place);
    CHECK(world.machines.size() == 1 && maker.bag[GunTurret] == 0);
    auto pos = world.machines.begin()->first;
    step(Action::Use);
    CHECK(maker.turret == pos);
    maker.in.pitch = 0;
    Cell block{pos[0], pos[1] + 1, pos[2] - 4};
    world.put(block, Plank);
    step(Action::Primary);
    CHECK(world.get(block) == Plank && !world.impacts.empty() &&
          world.impacts.back().cell == block && maker.toolDelay > 0);
    step(Action::Use);
    CHECK(!maker.operatingTurret());
    maker.in.pitch = -.66;
    step(Action::Use);
    CHECK(maker.operatingTurret());
    world.put(pos, Air);
    step(Action::None);
    CHECK(!maker.operatingTurret());
    maker.in.pitch = 0;
    for (auto t : {Tool::SparkPistol, Tool::StormCarbine, Tool::AK47}) {
      maker.toolDelay = 0;
      world.put(block, Plank);
      step(primaryAction(t));
      CHECK(maker.toolDelay > 0 && world.get(block) == Plank &&
            !world.impacts.empty() && world.impacts.back().cell == block);
    }
  }

  Game g;
  World &w = g.w;
  auto file =
      (filesystem::temp_directory_path() /
       ("ashline-factory-" +
        to_string(chrono::steady_clock::now().time_since_epoch().count()) +
        ".db"))
          .string();
  Cell crate{3, 19, -2}, generator{-3, 19, -4}, link{-3, 19, -3};
  {
    Store db(file, g, 73);
    w.workshop();
    for (int tick = 60; tick <= 840; tick += 60)
      w.runFactory(tick);
    CHECK(w.machines.at(crate).item == Plate &&
          w.machines.at(crate).stock == 1);
    CHECK(w.get({-4, 15, -2}) == Air);
    g.people["test"].bag[Ingot] = 7;
    g.people["test"].bag[Plate] = 12;
    g.clock = 840;
    db.save(g);
  }
  {
    Game again;
    Store db(file, again, 73);
    CHECK(again.w.machines == w.machines && again.clock == 840);
    CHECK(db.load("test").bag[Plate] == 12 && db.load("test").bag[Ingot] == 7);
    auto &factory = again.w;
    for (int t = 900; t <= 7200; t += 60)
      factory.runFactory(t);
    CHECK(factory.machines.at(crate).stock >= 9);
    auto &p = again.people["test"];
    p.operateMachine(factory, crate, Action::Take);
    CHECK(p.bag[Plate] >= 9 && factory.machines.at(crate).stock == 0);
    p.operateMachine(factory, crate, Action::Primary);
    db.save(again);
  }
  {
    Game last;
    Store db(file, last, 73);
    CHECK(last.w.get(crate) == Air && !last.w.machines.contains(crate));
  }
  filesystem::remove(file);
  World grid;
  Cell a{15, 19, 0}, b{16, 19, 0}, c{17, 19, 0}, d{18, 19, 0};
  grid.put(a, Generator);
  grid.put(b, Cable);
  grid.put(c, Battery);
  grid.put(d, Furnace);
  grid.machines[a].input = 1;
  for (int t = 60; t <= 300; t += 60)
    grid.runFactory(t);
  CHECK(grid.machines[c].charge == 60 && grid.machines[a].input == 0);
  grid.put(b, Air);
  grid.machines[d].input = 1;
  grid.runFactory(360);
  CHECK(grid.machines[d].stock == 1 && grid.machines[c].charge == 57);
  grid.put(c, Air);
  grid.machines[d].input = 1;
  grid.runFactory(420);
  CHECK(grid.machines[d].stock == 1 && grid.machines[d].input == 1);
  grid.put(b, Crate);
  grid.put(c, Belt);
  grid.put(d, Crate);
  auto &src = grid.machines[b];
  auto &dst = grid.machines[d];
  src.item = dst.item = IronOre;
  src.stock = 3;
  dst.stock = 64;
  grid.machines[c].dir = 1;
  grid.machines[a].input = 1;
  for (int t = 480; t <= 780; t += 60)
    grid.runFactory(t);
  CHECK(src.stock == 2 && dst.stock == 64 && grid.machines[c].stock == 1);
  {
    World field;
    Player camper;
    camper.y = 19;
    camper.in = {0, 0, -.66, Action::Place, Torch};
    camper.bag[Sticks] = camper.bag[Coal] = 1;
    camper.step(field, {});
    CHECK(field.machines.size() == 1 && !camper.bag[Coal] &&
          !camper.bag[Sticks]);
    auto pos = field.machines.begin()->first;
    CHECK(field.get(pos) == Torch);
    camper.cooldown = 0;
    for (int i = 0; i < 8; ++i) {
      camper.in.action = Action::Primary;
      camper.step(field, {});
    }
    CHECK(field.get(pos) == Air && field.machines.empty());
    CHECK(camper.bag[Coal] == 1 && camper.bag[Sticks] == 1);
  }
  Player p;
  p.y = 19;
  p.in = {0, 0, -.66, Action::Place, Furnace};
  World sandbox;
  p.step(sandbox, {});
  CHECK(sandbox.machines.empty());
  p.bag[Rock] = 6;
  p.bag[Plank] = 2;
  p.cooldown = 0;
  p.in.action = Action::Place;
  p.step(sandbox, {});
  CHECK(sandbox.machines.size() == 1 && !p.bag[Rock] && !p.bag[Plank]);
  p.bag[IronOre] = 2;
  p.in.action = Action::Use;
  p.step(sandbox, {});
  CHECK(p.bag[IronOre] == 1 && sandbox.machines.begin()->second.input == 1);
  p.cooldown = 0;
  for (int i = 0; i < 120; ++i) {
    CHECK(sandbox.machines.size() == 1);
    p.in.action = Action::Primary;
    p.step(sandbox, {});
  }
  CHECK(sandbox.machines.empty() && p.bag[IronOre] == 2 && p.bag[Rock] == 6);
  {
    Game session;
    Store db(":memory:", session, 73, true);
    auto &world = session.w;
    Player &builder = session.people["maker"];
    builder.y = 19;
    builder.in.pitch = -.37;
    builder.bag[Sticks] = 2;
    builder.bag[Rock] = 12;
    builder.bag[Plank] = 6;
    builder.bag[IronOre] = 6;
    auto craft = [&](int id) {
      builder.in.action = Action::Craft;
      builder.in.slot = id;
      builder.step(world, session.people);
    };
    CHECK(!builder.hasTool(Tool::Spear));
    builder.fieldAction(world, Action::Spear);
    CHECK(!builder.toolDelay);
    craft(item(Tool::Spear));
    CHECK(!builder.hasTool(Tool::Spear) && builder.bag[Sticks] == 2);
    world.put({0, 19, -2}, Bench);
    CHECK(builder.facingBench(world));
    CHECK(!builder.craft(world, item(Tool::Nova)) &&
          !builder.craft(world, Air));
    CHECK(!builder.craft(world, Battery));
    craft(item(Tool::Spear));
    CHECK(builder.hasTool(Tool::Spear) && !builder.bag[Sticks]);
    craft(item(Tool::Sword));
    craft(item(Tool::Sword));
    CHECK(builder.hasTool(Tool::Sword) && builder.bag[IronOre] == 3);
    builder.fieldAction(world, Action::Sword);
    CHECK(builder.fx == Cue::Sword && builder.toolDelay > 0);
    craft(Forge);
    craft(Generator);
    CHECK(builder.bag[Forge] == 1 && builder.bag[Generator] == 1);
    builder.bag[Sticks] = 10;
    builder.bag[Rock] = 7;
    builder.bag[Ingot] = 5;
    builder.bag[Coal] = 1;
    for (auto t : {Tool::StoneSword, Tool::StonePick, Tool::IronPick,
                   Tool::StoneHatchet, Tool::IronHatchet}) {
      craft(item(t));
      CHECK(builder.hasTool(t));
    }
    builder.bag[Scrap] = 6;
    craft(Hull);
    craft(Grating);
    CHECK(builder.bag[Hull] == 1 && builder.bag[Grating] == 1 &&
          builder.bag[Scrap] == 3);
    builder.food = 40;
    builder.health = 65;
    auto repair = [&] {
      builder.cooldown = 0;
      builder.in.slot = Scrap;
      builder.in.action = Action::Place;
      builder.step(world, session.people);
    };
    repair();
    CHECK(builder.health == 85 && builder.bag[Scrap] == 2);
    repair();
    repair();
    CHECK(builder.health == 100 && builder.bag[Scrap] == 1);
    builder.cooldown = 0;
    craft(Torch);
    CHECK(builder.bag[Torch] == 1 && !builder.bag[Sticks] &&
          !builder.bag[Coal] && !builder.bag[Rock] && !builder.bag[Ingot]);
    db.save(session);
    auto restored = db.load("maker");
    CHECK(restored.tools == builder.tools && restored.bag == builder.bag);

    // A prepared machine uses its kit even if no raw materials remain.
    world.put({0, 19, -2}, Air);
    restored.bag[Rock] = restored.bag[Plank] = 0;
    restored.in = {0, 0, -.66, Action::Place, Forge};
    restored.step(world, {});
    CHECK(!restored.bag[Forge] && world.machines.size() == 1);
    Cell pos = world.machines.begin()->first;
    auto &station = world.machines.at(pos);
    CHECK(station.type == Forge);
    auto load = [&](int b) {
      restored.in.slot = b;
      restored.operateMachine(world, pos, Action::Use);
    };
    restored.bag[IronOre] = 2;
    restored.bag[Log] = 1;
    restored.bag[Copper] = 1;
    load(Copper);
    CHECK(!station.input && restored.bag[Copper] == 1);
    load(IronOre);
    load(IronOre);
    world.runFactory(180);
    CHECK(station.input == 2 && !station.stock);
    load(Log);
    CHECK(station.charge == 4 && !restored.bag[Log]);
    world.runFactory(360);
    CHECK(station.input == 1 && station.stock == 1 && station.charge == 3);
    World copy;
    copy.put(pos, Forge);
    istringstream saved(machineState(pos, station));
    CHECK(readMachine(saved, copy) && copy.machines.at(pos) == station);
    restored.bag[Ingot] = 2;
    restored.operateMachine(world, pos, Action::Rotate);
    CHECK(world.get(pos) == Forge && restored.bag[Ingot] == 2);
    restored.operateMachine(world, pos, Action::Take);
    CHECK(restored.bag[Ingot] == 3 && station.input == 1);
    world.runFactory(540);
    restored.operateMachine(world, pos, Action::Take);
    CHECK(restored.bag[Ingot] == 4 && !station.input && !station.stock);
    restored.operateMachine(world, pos, Action::Rotate);
    CHECK(world.get(pos) == Furnace && restored.bag[Ingot] == 2);
  }
  {
    // Powered belts cannot load or extract from a primitive forge.
    World line;
    Cell left{-1, 32, 0}, right{1, 32, 0}, hearth{0, 32, 0};
    line.put(hearth, Forge);
    line.put(left, Belt);
    line.put(right, Belt);
    line.put({-1, 32, 1}, Solar);
    line.put({1, 32, 1}, Solar);
    auto &input = line.machines.at(left), &output = line.machines.at(right);
    input.dir = output.dir = 1;
    input.item = IronOre;
    input.stock = 1;
    auto &forge = line.machines.at(hearth);
    forge.item = Ingot;
    forge.stock = 1;
    line.runFactory(60);
    CHECK(input.stock == 1 && !output.stock && forge.stock == 1 &&
          !forge.input);
    line.put(hearth, Furnace);
    auto &powered = line.machines.at(hearth);
    powered.item = Ingot;
    powered.stock = 1;
    line.runFactory(120);
    CHECK(!input.stock && output.stock == 1 && powered.stock == 1);
  }
  cout << "Factory passed\n";
}
