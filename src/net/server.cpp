#include "save/worlds.hpp"
#include "sim/flight.hpp"
#include "sim/game.hpp"
#ifdef ASH_TEST_PAIRS
#include <unistd.h>
struct PipeLink : Link {
  int writer;
  PipeLink(int reader, int out) : writer(out) { fd = reader; }
  bool pump() {
    char buf[4096];
    auto n = read(fd, buf, sizeof buf);
    if (!n)
      return false;
    if (n > 0)
      input.append(buf, n);
    if (!output.empty()) {
      auto sent = write(writer, output.data(), output.size());
      if (sent > 0)
        output.erase(0, sent);
    }
    return true;
  }
};
#endif
#include <chrono>
#include <csignal>
#include <iostream>
#include <thread>
using namespace std;
using namespace chrono;
static volatile sig_atomic_t stopped = 0;
string edit(Cell p, int b) {
  return "E " + to_string(p[0]) + " " + to_string(p[1]) + " " +
         to_string(p[2]) + " " + to_string(b) + "\n";
}
int main(int argc, char **argv) try {
  Game g;
  g.w.allowCreative = argc > 4 && string(argv[4]) == "--creative";
  Store db(argc > 1 ? argv[1] : "server.db", g,
           argc > 3 ? stoi(argv[3]) : rollSeed());
  int port = argc > 2 ? stoi(argv[2]) : 4177;

#ifdef ASH_TEST_PAIRS
  // The integration harness provides two connected, nonblocking streams.
  vector<PipeLink> peers;
  signal(SIGPIPE, SIG_IGN);
  for (int i = 4; i + 1 < argc; i += 2)
    peers.emplace_back(stoi(argv[i]), stoi(argv[i + 1]));
#else
  vector<Link> peers;
  auto listener = listenLocal(port);
#endif
  signal(SIGINT, [](int) { stopped = 1; });
  signal(SIGTERM, [](int) { stopped = 1; });
  cout << "Ashline LAN server on " << port << " seed " << g.w.seed << endl;
  map<string, int> silent;
  auto next = steady_clock::now();
  while (!stopped) {
    next = max(next + microseconds(16667), steady_clock::now());
#ifndef ASH_TEST_PAIRS
    if (peers.size() < 16) {
      auto fd = acceptPeer(listener);
      if (fd >= 0)
        peers.push_back(Link{fd});
    }
#endif
    for (auto &c : peers) {
      bool ok = c.pump();
      string line;
      for (int budget = 0; ok && c.line(line); budget++) {
        if (budget > 90 || line.size() > 160) {
          ok = false;
          break;
        }
        istringstream s(line);
        if (c.id.empty()) {
          if (line.empty() || line.size() > 16 ||
              line.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNO"
                                     "PQRSTUVWXYZ0123456789_") !=
                  string::npos ||
              g.people.contains(line)) {
            ok = false;
            break;
          }
          c.id = line;
          auto &p = g.people[line];
          p = db.load(line);
          if (p.aboard >= 0)
            p.disembark(g.w);
          p.creative = p.creative && g.w.allowCreative;
          while (p.blocked(g.w))
            p.y++;
          c.output =
              "W " + to_string(g.w.seed) + " " + to_string(g.w.allowCreative) +
              " " + to_string(g.w.rivers) + " " + to_string(g.w.biomes) + " " +
              to_string(g.w.varied) + " " + to_string(g.w.richTerrain) + " " +
              to_string(g.w.groves) + " " + to_string(g.w.coasts) + " " +
              to_string(g.w.climate) + " " + to_string(g.w.tallPines) + " " +
              to_string(g.w.cities) + " " + to_string(g.w.burnt) + " " +
              to_string(g.w.spawn[0]) + " " + to_string(g.w.spawn[1]) + " " +
              to_string(g.w.spawn[2]) + " " + to_string(g.w.wrecks) + " " +
              to_string(g.w.warZones) + "\n";
          c.output += "A " + wildlifeState(g.w) + "\n";
          for (auto &[pos, b] : g.w.edits)
            c.output += edit(pos, b);
          for (auto &[pos, m] : g.w.machines)
            c.output += "M " + machineState(pos, m) + "\n";
        } else {
          // One tick of input: "<keys> <yaw> <pitch> <action> <slot> [speed]".
          // Never trust a client: reject anything out of range.
          Input i;
          int action;
          if (!(s >> i.keys >> i.yaw >> i.pitch >> action >> i.slot) ||
              !(abs(i.yaw) < 1e6 && abs(i.pitch) <= 1.56) ||
              !validAction(action) || i.keys < 0 || i.keys > Move::All ||
              (action == int(Action::Craft)
                   ? !hasRecipe(i.slot)
                   : !isMaterial(i.slot) && !isMachine(i.slot) &&
                         !placeableFromBag(i.slot))) {
            ok = false;
            break;
          }
          int speed;
          unsigned look;
          if (s >> speed)
            i.creativeSpeed = clamp(speed, Input::minSpeed, Input::maxSpeed);
          if (s >> look) // the robot's look, checked by unpacking it
            i.avatar = Avatar::unpack(look).pack();
          i.action = Action(action);
          auto &old = g.people[c.id].in;
          // Keep an action the simulation hasn't consumed yet.
          if (i.action == Action::None) {
            i.action = old.action;
            if (old.action == Action::Craft)
              i.slot = old.slot;
          }
          old = i;
          silent[c.id] = 0;
        }
      }
      if (!ok) {
        if (!c.id.empty()) {
          db.save(g);
          silent.erase(c.id);
          g.people.erase(c.id);
        }
        c.closeLink();
      }
    }
    erase_if(peers, [](auto &c) { return c.fd < 0; });
    unsigned previousImpact = g.w.impactSerial;
    for (auto &[id, p] : g.people) {
      if (silent[id] < 31)
        ++silent[id];
      if (silent[id] > 30 && p.piloting())
        p.in.keys = 0;
      p.step(g.w, g.people);
    }
    g.carryCrew();
    g.clock = (g.clock + 1) % 72000;
    g.w.advance(g.clock);
    g.watchPlayers();
    g.w.grow(g.clock);
    g.w.flowWater(g.clock);
    g.w.runFactory(g.clock);
    string msg;
    // Cosmetic only. Only send fresh marks to clients present for the shot.
    size_t fresh =
        min<size_t>(g.w.impactSerial - previousImpact, g.w.impacts.size());
    for (size_t i = g.w.impacts.size() - fresh; i < g.w.impacts.size(); i++) {
      auto &m = g.w.impacts[i];
      ostringstream s;
      s << setprecision(12) << "I";
      for (auto v : m.cell)
        s << " " << v;
      for (auto v : m.point)
        s << " " << v;
      for (auto v : m.normal)
        s << " " << v;
      msg += s.str() + " " + to_string(m.radius) + "\n";
    }
    if (g.w.faunaChanged)
      msg += "A " + wildlifeState(g.w) + "\n";
    for (auto &f : g.w.flights)
      if (age(g.clock, f.birth) == 1) {
        ostringstream s;
        s << "R " << f.birth << " " << int(f.kind);
        for (auto x : f.start)
          s << " " << x;
        for (auto x : f.end)
          s << " " << x;
        s << " " << f.travel << " " << f.ship;
        msg += s.str() + "\n";
      }
    if (g.w.faunaChanged || !g.w.pendingEdits.empty() ||
        !g.w.machineChanges.empty()) {
      for (auto &[pos, b] : g.w.pendingEdits)
        msg += edit(pos, b);
      for (auto p : g.w.machineChanges)
        if (g.w.machines.contains(p))
          msg += "M " + machineState(p, g.w.machines.at(p)) + "\n";
      db.save(g);
      g.w.staleChunks.clear();
      g.w.staleWater.clear();
    } else if (g.clock % 300 == 0 && !g.people.empty())
      db.save(g);
    if (g.clock % 3 == 0) {
      msg += "T " + to_string(g.clock) + "\n";
      msg += "D " + fleetState(g.w) + "\n";
      if (!g.w.tanks.empty())
        msg += "K " + tankState(g.w) + "\n";
      for (auto &[id, p] : g.people) {
        msg += "P " + state(id, p) + "\n";
        if (p.operatingTurret())
          msg += "U " + id + " " + to_string(p.turret[0]) + " " +
                 to_string(p.turret[1]) + " " + to_string(p.turret[2]) + " " +
                 to_string(p.toolDelay) + "\n";
      }
      msg += ".\n";
    }
    for (auto &c : peers)
      if (!c.id.empty())
        c.output += msg;
    if (g.clock % 600 == 0) {
      vector<ChunkKey> near;
      for (auto &[id, p] : g.people)
        near.push_back(chunkOf(p.feet()));
      g.w.unloadFarChunks(near, 2); // keep chunks near any player
    }
    this_thread::sleep_until(next);
  }
  db.save(g);
  return 0;
} catch (exception &e) {
  cerr << e.what() << endl;
  return 1;
}
