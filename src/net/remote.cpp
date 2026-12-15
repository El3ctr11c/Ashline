// ===========================================================================
//  remote.cpp  —  playing on a dedicated server
// ===========================================================================
//  Online, the client does not simulate anything. Every tick it sends its
//  Input; the server simulates and sends back what changed, as lines of
//  text. The first character of each line says what it is:
//
//    W seed creative rivers biomes   world settings (once, on join)
//    E x y z block                   a block edit
//    M ...                           a machine's state       (store.cpp)
//    A ...                           wildlife snapshot       (net.cpp)
//    R birth kind x y z x y z        a projectile was launched
//    D ...                           airship positions       (flight.cpp)
//    T clock                         start of a tick: the world clock
//    P name ...                      one player's state      (store.cpp)
//    U name x y z delay              temporary turret control
//    .                               end of tick: all players were sent
//
//  Server side: server.cpp.
#include "client/client.hpp"
#include "sim/flight.hpp"
using namespace std;

void connectToServer(RemoteSession &r, const Launch &launch) {
  r.link.fd = dial(launch.host, launch.port);
  r.link.output = launch.name + "\n"; // the first line we send is our name
}

void receiveFromServer(RemoteSession &r, Game &g, ClientState &c) {
  if (!r.link.pump())
    throw runtime_error("Disconnected. Check unique player name and server.");
  string line;
  while (r.link.line(line)) {
    istringstream s(line);
    char type;
    s >> type;
    if (type == 'W')
      s >> g.w.seed >> g.w.allowCreative >> g.w.rivers >> g.w.biomes >>
          g.w.varied >> g.w.richTerrain >> g.w.groves >> g.w.coasts >>
          g.w.climate >> g.w.tallPines >> g.w.cities >> g.w.burnt >>
          g.w.spawn[0] >> g.w.spawn[1] >> g.w.spawn[2] >> g.w.wrecks >>
          g.w.warZones;
    if (type == 'I') {
      Impact m;
      if (!(s >> m.cell[0] >> m.cell[1] >> m.cell[2] >> m.point[0] >>
            m.point[1] >> m.point[2] >> m.normal[0] >> m.normal[1] >>
            m.normal[2] >> m.radius) ||
          !(m.radius > 0 && m.radius <= .5))
        throw runtime_error("Invalid impact");
      g.w.addImpact(m);
    }
    if (type == 'E') {
      Cell p;
      int b;
      if (!(s >> p[0] >> p[1] >> p[2] >> b) || b < 0 || b >= Count)
        throw runtime_error("Invalid edit");
      g.w.put(p, b);
      g.w.pendingEdits.clear(); // the server saves edits, not us
      g.w.fluidQueue.clear();   // ...and moves the water
    }
    if (type == 'M' && !readMachine(s, g.w))
      throw runtime_error("Invalid factory state");
    g.w.machineChanges.clear();
    if (type == 'A' && !readWildlife(s, g.w))
      throw runtime_error("Invalid wildlife snapshot");
    if (type == 'R') {
      Flight f;
      int kind;
      if (!(s >> f.birth >> kind >> f.start[0] >> f.start[1] >> f.start[2] >>
            f.end[0] >> f.end[1] >> f.end[2]))
        throw runtime_error("Invalid effect");
      if (s >> f.travel >> f.ship &&
          (f.travel < 0 || f.travel > 600 || f.ship < -1 || f.ship >= 2))
        throw runtime_error("Invalid effect");
      f.kind = Projectile(kind);
      g.w.flights.push_back(f);
    }
    if (type == 'D' && !readFleet(s, g.w))
      throw runtime_error("Invalid fleet snapshot");
    if (type == 'K' && !readTanks(s, g.w))
      throw runtime_error("Invalid tank snapshot");
    if (type == 'T') {
      s >> g.clock;
      g.w.time = g.clock;
      g.watchPlayers(); // (sees positions as of the previous tick)
      // Projectiles that have landed turn into explosions (visual only;
      // the server sends surface marks separately).
      erase_if(g.w.flights, [&](auto &f) {
        if (age(g.clock, f.birth) < flightTicks(f))
          return false;
        g.w.bursts.push_back({f.end, g.clock});
        return true;
      });
      erase_if(g.w.bursts, [&](auto &b) { return age(g.clock, b.start) > 60; });
      r.pending.clear();
    }
    if (type == 'P') {
      Player p;
      string name;
      if (readState(s, name, p))
        r.pending[name] = p;
    }
    if (type == 'U') {
      string name;
      Cell pos;
      int delay;
      if (s >> name >> pos[0] >> pos[1] >> pos[2] >> delay &&
          r.pending.contains(name)) {
        r.pending[name].turret = pos;
        r.pending[name].toolDelay = delay;
      }
    }
    // Swap in the complete set of players at once, so we never draw a
    // half-received tick.
    if (type == '.' && r.pending.contains(c.id)) {
      g.people = r.pending;
      if (!c.ready) {
        c.in = g.people[c.id].in; // start from where the server put us
        c.ready = true;
      }
    }
  }
}

void sendInput(RemoteSession &r, const Input &in) {
  ostringstream s;
  s << in.keys << " " << in.yaw << " " << in.pitch << " "
    << int(in.action)
    // Empty hands use the same non-material placeholder as tools on the wire.
    << " " << (in.slot == Air ? Bench : in.slot) << " " << in.creativeSpeed
    << " " << in.avatar << "\n";
  r.link.output += s.str();
}
