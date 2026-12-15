#include "sim/game.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
#include "sim/airship.hpp"
#include "sim/flight.hpp"
using namespace std;
int main() {
  Game g;
  auto &w = g.w;
  auto file =
      filesystem::temp_directory_path() /
      ("ashflight" +
       to_string(chrono::steady_clock::now().time_since_epoch().count()) +
       ".db");
  {
    // New worlds have no airships until a shipyard builds one.
    auto fresh = filesystem::temp_directory_path() / "ashflight-new.db";
    filesystem::remove(fresh);
    Game made;
    {
      Store db(fresh.string(), made, 73);
      CHECK(made.w.richTerrain && !made.w.ships[0].built &&
            !made.w.ships[1].built);
      CHECK(made.w.launchAirship({0, 44, 0}) && made.w.ships[0].built &&
            !made.w.ships[1].built);
      db.save(made);
    }
    Game reloaded;
    {
      Store db(fresh.string(), reloaded, 73);
      CHECK(reloaded.w.ships[0].built && !reloaded.w.ships[1].built);
    }
    filesystem::remove(fresh);
  }
  {
    // The rest uses a classic (version 4) save, where both ships exist.
    sqlite3 *raw;
    sqlite3_open(file.string().c_str(), &raw);
    sqlite3_exec(raw,
                 "CREATE TABLE terrain_version(v INTEGER);"
                 "INSERT INTO terrain_version VALUES(4)",
                 nullptr, nullptr, nullptr);
    sqlite3_close(raw);
    Store db(file.string(), g, 73);
    auto &p = g.people["Ada"];
    p = db.load("Ada");
    auto &q = g.people["Bo"];
    q = db.load("Bo");
    auto step = [&](Player &who, Action action, int keys = 0) {
      who.in.action = action;
      who.in.keys = keys;
      who.step(w, g.people);
      g.carryCrew();
    };
    auto standAt = [](Player &who, double x, double z) {
      who.deck = {x, Deck::Floor, z};
    };
    // Boarding: both climb aboard ship 0 and stand on its deck.
    step(p, Action::Helm);
    step(q, Action::Helm);
    CHECK(p.aboard == 0 && q.aboard == 0 && p.station == -1);
    CHECK(p.deck == Deck::boarding);
    auto onDeck = [&](const Player &who) {
      auto at = Deck::toWorld(w.ships[who.aboard], who.deck);
      return abs(who.x - at[0]) < 1e-9 && abs(who.y - at[1]) < 1e-9 &&
             abs(who.z - at[2]) < 1e-9;
    };
    CHECK(onDeck(p) && p.y < w.ships[0].y - 6);
    // Walking: forward (look 0 is toward the bow) is -z on the deck, and
    // the rails keep everyone aboard.
    p.in.yaw = 0;
    for (int i = 0; i < 20; i++)
      step(p, Action::None, Move::Forward);
    CHECK(p.deck[2] < Deck::boarding[2] - 1 && onDeck(p));
    p.in.yaw = 1.5708; // to starboard, for a long walk
    for (int i = 0; i < 200; i++)
      step(p, Action::None, Move::Forward);
    CHECK(p.deck[0] < Deck::HalfBeam && p.deck[0] > 1.4); // at a cannon mount
    // The helm: E at its post takes it; nobody else can while it's held.
    standAt(p, 0, -4.4);
    p.in.yaw = 0; // facing the bow, and the wheel
    step(p, Action::Use);
    CHECK(p.piloting() && p.deck[2] == Deck::posts[0].z);
    standAt(q, .3, -4.3);
    q.in.yaw = 0;
    step(q, Action::Use);
    CHECK(q.station == -1);
    // Flying uses power and carries the crew along.
    auto initial = w.ships;
    double charge = w.ships[0].power;
    p.in.yaw = 0;
    step(p, Action::None, Move::Forward | Move::Right | Move::Up);
    CHECK(w.ships[0].x > initial[0].x && w.ships[0].yaw > initial[0].yaw &&
          w.ships[0].y > initial[0].y && w.ships[0].power < charge);
    CHECK(w.ships[1] == initial[1] && onDeck(q) && onDeck(p));
    // With no power the ship just hangs there.
    w.ships[0].power = 0;
    auto stuck = w.ships[0];
    step(p, Action::None, Move::Forward);
    CHECK(w.ships[0].x == stuck.x);
    // The biofuel generator burns a log into charge over time.
    standAt(q, -.2, 5.8);
    q.in.yaw = -1.3; // looking to port, at the generator
    q.bag[Log] = 2;
    step(q, Action::Use);
    CHECK(q.bag[Log] == 1 && w.ships[0].fuel == Deck::biofuel(Log));
    for (int t = 1; t <= 600; t++)
      w.advance(t);
    CHECK(abs(w.ships[0].power - 600 * Deck::Charging) < 1e-6 &&
          w.ships[0].fuel == Deck::biofuel(Log) - 600);
    // Fitting a battery makes the bank bigger.
    standAt(q, .2, 5.8);
    q.in.yaw = 1.3; // and to starboard, at the battery bank
    q.bag[Battery] = 1;
    step(q, Action::Use);
    CHECK(w.ships[0].cells == 1 && q.bag[Battery] == 0);
    // Supply drops still fall from the helm in Sky Front.
    step(p, Action::DropBomb);
    CHECK(w.flights.empty());
    w.raids = true;
    step(q, Action::DropBomb);
    CHECK(w.flights.empty());
    step(p, Action::DropBomb);
    CHECK(w.flights.size() == 1);
    w.advance(165);
    CHECK(w.flights.empty() && w.bursts.size() == 1);
    w.raids = false;
    // Gunnery: q mans starboard cannon 2 and aims at ship 1, moored 40 m
    // off the starboard side. Ship 1 has a passenger, r.
    auto &r = g.people["Cy"];
    r = db.load("Cy");
    r.aboard = 1;
    standAt(r, 0, 3);
    w.ships[0].power = 300;
    auto &target = w.ships[1];
    Point side = Deck::toWorld(w.ships[0], {40, 0, 0});
    target.x = side[0], target.y = w.ships[0].y, target.z = side[2];
    target.yaw = w.ships[0].yaw;
    g.carryCrew();
    standAt(q, 1.2, -1.6);
    q.in.yaw = 1.5;
    step(q, Action::Use);
    CHECK(q.gunning() && q.station == 2);
    Flight shot{};
    for (double aim = -.3; aim < .5 && shot.ship != 1; aim += .02) {
      w.flights.clear();
      q.toolDelay = 0;
      q.in.yaw = Deck::posts[2].facing;
      q.in.pitch = aim;
      step(q, Action::Primary);
      CHECK(w.flights.size() == 1 && q.fx == Cue::Cannon);
      shot = w.flights.back();
    }
    CHECK(shot.kind == Projectile::Cannonball && shot.ship == 1 &&
          shot.travel > 10 && shot.travel < 40);
    CHECK(w.ships[0].power < 300 && q.toolDelay > 0);
    // Out of arc: aiming forward still fires out to starboard.
    double yawNow = 0, pitchNow = 2;
    Deck::aimCannon(2, yawNow, pitchNow);
    CHECK(yawNow > .4 && pitchNow == Deck::CannonHigh);
    int fired = shot.birth;
    for (int t = fired + 1; t <= fired + shot.travel; t++)
      w.advance(t);
    CHECK(w.ships[1].hull == Deck::MaxHull - Deck::CannonDamage &&
          !w.bursts.empty() && w.bursts.back().damage > 0);
    // Enough hits wreck it: r falls, and it comes back home in time.
    w.ships[1].hull = 1;
    w.flights = {shot};
    w.flights[0].birth = w.time;
    for (int t = w.time + 1; !w.flights.empty(); t++)
      w.advance(t);
    CHECK(!w.ships[1].built && w.ships[1].wreck == Deck::WreckReturn);
    double height = r.y;
    step(r, Action::None);
    CHECK(r.aboard == -1 && r.y < height);
    for (int t = w.time + 1, n = 0; n < Deck::WreckReturn; t++, n++)
      w.advance(t);
    CHECK(w.ships[1] == airshipHomes[1]);
    g.people.erase("Cy");
    // Repairs take plates; leaving a station is E again.
    step(q, Action::Use);
    CHECK(q.station == -1);
    w.ships[0].hull = 100;
    standAt(q, 0, 5.6);
    q.in.yaw = 3.1; // facing the stern, and the locker
    q.bag[Plate] = 1;
    step(q, Action::Use);
    CHECK(w.ships[0].hull == 160 && q.bag[Plate] == 0);
    // Crew state travels in the player line, and the fleet's condition in
    // the fleet line.
    {
      string id;
      Player copy;
      istringstream line(state("Bo", q));
      CHECK(readState(line, id, copy) && copy.aboard == 0 &&
            copy.station == -1 && copy.deck == q.deck);
      World other;
      istringstream fleet(fleetState(w));
      CHECK(readFleet(fleet, other) && other.ships == w.ships);
    }
    // F4 climbs down to the ground.
    step(p, Action::Helm);
    CHECK(p.aboard == -1 && p.station == -1 && !p.blocked(w));
    step(q, Action::Helm);
    CHECK(q.aboard == -1);
    auto parked = w.ships;
    p.x = 190;
    step(p, Action::Helm);
    CHECK(p.aboard == -1);
    w.advance(w.time + 3000);
    CHECK(w.ships[0].x == parked[0].x && w.bursts.empty());
    db.save(g);
  }
  Game reloaded;
  {
    Store db(file.string(), reloaded, 73);
    CHECK(reloaded.w.ships == w.ships);
  }
  filesystem::remove(file);
  // A cannonball fired down at the ground leaves a mark.
  Game lab;
  auto &gunner = lab.people["Test"];
  gunner.y = 19;
  gunner.in.action = Action::Helm;
  gunner.step(lab.w, lab.people);
  CHECK(gunner.aboard == 0);
  gunner.deck = {1.4, Deck::Floor, -1.6};
  gunner.in.yaw = 1.5;
  gunner.in.action = Action::Use;
  gunner.step(lab.w, lab.people);
  CHECK(gunner.station == 2);
  gunner.in.yaw = Deck::posts[2].facing;
  gunner.in.pitch = Deck::CannonLow;
  gunner.in.action = Action::Primary;
  gunner.step(lab.w, lab.people);
  CHECK(lab.w.flights.size() == 1 && lab.w.flights[0].ship == -1);
  auto ball = lab.w.flights[0];
  CHECK(lab.w.get(ball.end) != Air);
  for (int t = 1; t <= ball.travel; t++)
    lab.w.advance(t);
  CHECK(lab.w.flights.empty() && lab.w.get(ball.end) != Air);
  // No F4 needed: dropping onto a deck (or into the console) is boarding.
  {
    Game sky;
    auto &jumper = sky.people["Jo"];
    auto above = Deck::toWorld(sky.w.ships[0], {1, Deck::Floor + 1.5, 3});
    jumper.x = above[0], jumper.y = above[1], jumper.z = above[2];
    for (int t = 0; t < 30 && jumper.aboard < 0; t++)
      jumper.step(sky.w, sky.people);
    CHECK(jumper.aboard == 0 && abs(jumper.deck[0] - 1) < 1e-9 &&
          abs(jumper.deck[2] - 3) < 1e-9 && jumper.health == 100);
    for (int t = 0; t < 60; t++)
      jumper.step(sky.w, sky.people);
    CHECK(jumper.aboard == 0 && jumper.deck[1] == Deck::Floor);
    auto &other = sky.people["Al"];
    auto console =
        Deck::toWorld(sky.w.ships[0], {0, Deck::Floor + 1, Deck::console.cz()});
    other.x = console[0], other.y = console[1], other.z = console[2];
    other.step(sky.w, sky.people);
    CHECK(other.aboard == 0 && Deck::walkable(other.deck[0], other.deck[2]));
    // Far below the deck nothing happens.
    Player ground;
    ground.y = 19;
    CHECK(!ground.stepOntoDeck(sky.w));
  }
  // A shipyard on a powered grid charges a ship moored over it.
  {
    World yard;
    Cell gen{0, 30, 0}, dock{1, 30, 0};
    yard.put(gen, Generator);
    yard.put(dock, Shipyard);
    yard.machines[gen].input = 2;
    yard.ships[0] = {1.5, 50, .5, 0};
    yard.ships[0].power = 100;
    yard.ships[1].built = false;
    yard.runFactory(60);
    CHECK(yard.ships[0].power == 112 && yard.machines[gen].input == 1);
  }
  cout << "Flight passed\n";
}
