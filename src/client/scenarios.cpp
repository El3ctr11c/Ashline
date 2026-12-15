// ===========================================================================
//  scenarios.cpp  —  which world to open, and how preset worlds begin
// ===========================================================================
//  Normal play just loads a save. The preset worlds (relay yard, creative
//  lab, ...) additionally build a demo the first time they are opened, and
//  "capture" scenes put the camera somewhere specific for screenshots and
//  smoke tests (see README for the list).
#include "client/client.hpp"
#include "sim/airship.hpp"
#include <filesystem>
using namespace std;

Launch parseLaunch(int argc, char **argv) {
  Launch l;
  if (argc > 1)
    l.choice = argv[1];
  l.online = l.choice == "join";
  l.capture = l.choice == "capture";
  if (l.capture && argc > 3)
    l.scene = argv[3];
  if (l.online) {
    if (argc < 4)
      throw runtime_error("join IPv4 NAME [PORT]");
    l.host = argv[2];
    l.name = argv[3];
    if (argc > 4)
      l.port = stoi(argv[4]);
  } else if (argc > 2)
    l.seed = stoi(argv[2]);
  return l;
}

// Save file for each preset, or the file named on the command line.
static string worldFile(const Launch &l) {
  if (l.capture)
    return ":memory:"; // SQLite's throwaway in-memory database
  for (auto [flag, file] : {pair{"--atlas", "atlas.db"},
                            {"--front", "front.db"},
                            {"--river", "river.db"},
                            {"--relay", "relay.db"},
                            {"--lab", "lab.db"},
                            {"--workshop", "workshop.db"}})
    if (l.choice == flag)
      return file;
  return l.choice; // a file name, or "solo.db" from the title screen
}

Scenario describeScenario(const Launch &l) {
  Scenario s;
  s.file = worldFile(l);
  s.firstVisit = !filesystem::exists(s.file);
  s.tutorial =
      l.choice == "--relay" || l.scene == "relay" || l.scene == "storm";
  s.startLab = (l.choice == "--lab" && s.firstVisit) || l.scene == "lab" ||
               l.scene == "power";
  s.startFactory = s.startLab || (l.choice == "--workshop" && s.firstVisit) ||
                   l.scene == "factory" || l.scene == "inventory";
  return s;
}

ClientState initialClientState(const Launch &l, const Scenario &s) {
  ClientState c;
  if (l.online) {
    c.id = l.name;
    c.ready = false; // wait for the server's first snapshot
  }
  c.tool = s.tutorial ? Tool::Wiring : Tool::None;
  if (!l.capture) // captures show the default robot...
    c.loadAvatar();
  else if (const char *look = getenv("ASHLINE_AVATAR")) // ...unless told
    c.avatar = Avatar::unpack(strtoul(look, nullptr, 10)).pack();
  c.menu = l.scene == "power"       ? Sequencer
           : l.scene == "inventory" ? Generator
                                    : 0;
  // New players get the controls panel; demos and captures start clean.
  c.help = !s.tutorial && !s.startLab && l.choice != "--lab" &&
           l.choice != "--workshop" && l.choice != "--front" && !l.capture &&
           l.scene != "factory";
  if (l.scene == "self" || l.scene == "self-spear" || l.scene == "crew")
    c.camera = CameraView::Behind;
  if (l.scene == "face")
    c.camera = CameraView::Front;
  if (l.scene == "mining") {
    c.atBench = true;
    c.menu = item(Tool::StonePick);
  }
  if (l.scene == "front-kit") {
    c.atBench = true;
    c.menu = GunTurret;
  }
  if (l.scene == "impacts")
    c.tool = Tool::AK47;
  if (l.scene == "spark")
    c.tool = Tool::SparkPistol;
  if (l.scene == "storm-gun")
    c.tool = Tool::StormCarbine;
  if (l.scene == "pick")
    c.tool = Tool::IronPick;
  if (l.scene == "hatchet")
    c.tool = Tool::StoneHatchet;
  if (l.scene == "bench") {
    c.atBench = true;
    c.menu = item(Tool::Sword);
  }
  if (l.scene == "robot") { // the inventory's ROBOT tab
    c.menu = Soil;
    c.robotPage = true;
    c.robotRow = Avatar::Head;
  }
  if (l.scene == "sword")
    c.tool = Tool::Sword;
  if (l.scene == "spear" || l.scene == "self-spear")
    c.tool = Tool::Spear;
  return c;
}

// --- Preset worlds
// ------------------------------------------------------------

// Relay yard: a two-switch AND circuit to learn wiring.
static void setupRelayYard(Game &g, Player &p, const Launch &l) {
  g.w.relayYard();
  p.creative = true;
  p.x = .5;
  p.y = 20.65;
  p.z = 4.1;
  p.in.pitch = -.49;
  g.clock = l.scene == "storm" ? 9100 : 1200;
}

// Workshop or creative lab: machines pre-built and run for 14 seconds so
// the factory is already busy, plus a pack of materials.
static void setupFactory(Game &g, Player &p, bool lab) {
  if (lab)
    g.w.showcase();
  else
    g.w.workshop();
  p.z = 3.6;
  p.in.pitch = -.23;
  if (lab) {
    p.creative = true;
    p.x = -1.5;
    p.y = 21.8;
    p.z = 5.6;
    p.in.yaw = -.14;
    p.in.pitch = -.34;
  }
  p.bag[Log] = 10;
  p.bag[Plank] = 24;
  p.bag[IronOre] = 14;
  p.bag[Rock] = 32;
  p.bag[Ingot] = 6;
  p.bag[Plate] = 2;
  for (int i = 1; i <= 14; i++)
    g.w.runFactory(i * 60);
  g.clock = 840;
}

// --- Capture scenes
// -----------------------------------------------------------

// "pit": a fixed excavation straddling a chunk border, made with ordinary
// terrain edits, to check that dug terrain is seamless.
static void digTestPit(Game &g, Player &p) {
  for (int x = -4; x <= 3; x++)
    for (int z = -8; z < 0; z++)
      for (int y = 14; y <= 19; y++)
        if (pow(x + .5, 2) + pow(z + 4.5, 2) + pow((y - 19) * .82, 2) < 10)
          g.w.put({x, y, z}, Air);
  p.z = 1.7;
  p.in.pitch = -.55;
}

// Applies every camera placement a launch asks for. Several can apply in
// sequence (e.g. a preset followed by a capture scene).
// Capture scene "campfire": a lit campfire at dusk, with a block just
// broken beside it so debris shows.
static void lightCampfire(Game &g, Player &p) {
  int h = g.w.height(2, -4);
  Cell fire{2, h + 1, -4};
  g.w.put(fire, Campfire);
  auto &m = g.w.machines[fire];
  m.charge = 60;
  m.input = 3;
  p.x = 2.5;
  p.z = -.5;
  p.y = h + 1;
  p.in.yaw = 0;
  p.in.pitch = -.3;
  p.emit(Cue::Break, {3, h, -3});
  g.clock = 52000; // dusk
}

// Capture scene "herd": stand a few metres from the nearest deer (or the
// animal ASHLINE_ANIMAL names), looking at it. ASHLINE_CLOCK (if set) picks the
// time of day, to see different moments of the animals' routine.
static void watchHerd(Game &g, Player &p) {
  if (auto clock = getenv("ASHLINE_CLOCK"))
    g.clock = g.w.time = atoi(clock);
  // ASHLINE_SPECIES (a Species number): first go to the nearest region
  // with that kind of animal.
  auto wanted = getenv("ASHLINE_SPECIES");
  if (wanted)
    for (int r = 0; r < 40; r++) {
      bool found = false;
      for (int i = -r; i <= r && !found; i++)
        for (int j = -r; j <= r && !found; j++) {
          if (max(abs(i), abs(j)) != r)
            continue;
          for (auto &a : g.w.wildlife(i * 52 + 7, j * 52 - 6, g.clock))
            if (!a.dead && int(a.species()) == atoi(wanted)) {
              p.x = a.feet[0] + 8, p.z = a.feet[2];
              p.y = g.w.height(floor(p.x), floor(p.z)) + 1;
              found = true;
              break;
            }
        }
      if (found)
        break;
    }
  for (auto &a : g.w.wildlife(p.x, p.z, g.clock)) {
    // ASHLINE_ANIMAL: 0-3 the herd, 4-5 rabbits, 6-10 birds, 11-12
    // squirrels (default: the herd). ASHLINE_SPECIES picks the kind.
    auto pick = getenv("ASHLINE_ANIMAL");
    if (a.dead || (pick ? a.id[2] != atoi(pick) : a.bird()) ||
        (wanted && int(a.species()) != atoi(wanted)))
      continue;
    // ASHLINE_SIDE: look at it side-on, whatever is in the way.
    if (getenv("ASHLINE_SIDE")) {
      double dx = 2.6 * cos(a.heading), dz = -2.6 * sin(a.heading);
      p.x = a.feet[0] + dx;
      p.z = a.feet[2] + dz;
      p.y = a.feet[1] - .6;
      p.in.yaw = atan2(-dx, dz);
      p.in.pitch = 0;
      return;
    }
    // Try directions until nothing blocks the view.
    for (int k = 0; k < 16; k++) {
      double far = getenv("ASHLINE_ANIMAL") || wanted ? 3 : 7,
             angle = k * .3927, dx = far * cos(angle), dz = far * sin(angle);
      bool clear = true;
      for (double t = .1; t <= 1 && clear; t += .05)
        for (double up : {.6, 1.4, 2.4})
          clear &= !g.w.get({int(floor(a.feet[0] + dx * t)),
                             int(floor(a.feet[1] + up)),
                             int(floor(a.feet[2] + dz * t))});
      if (!clear)
        continue;
      p.x = a.feet[0] + dx;
      p.z = a.feet[2] + dz;
      p.y = a.feet[1] + .3;
      p.in.yaw = atan2(-dx, dz);
      p.in.pitch = getenv("ASHLINE_ANIMAL") ? -.4 : -.12;
      return;
    }
  }
}

static void placeCamera(Game &g, Player &p, const Launch &l,
                        const Scenario &s) {
  const string &scene = l.scene;
  bool river = l.choice == "--river" && s.firstVisit;
  if (river || scene == "river" || scene == "rain" || scene == "title") {
    p.creative = true;
    p.x = 19;
    p.y = 21;
    p.z = -6;
    p.in.yaw = .38;
    p.in.pitch = -.29;
    g.clock = scene == "rain" ? 9100 : 2000;
  }
  if (scene == "title")
    p.in.yaw = .16;
  // Flowing water (water.cpp): a tower pouring water off its top onto a
  // concrete yard, beside a pool. The water runs until it settles.
  if (scene == "water" || scene == "pool") {
    p.creative = true;
    int X = 40, Z = 30, h = g.w.height(X, Z);
    for (int x = X - 12; x <= X + 12; x++)
      for (int z = Z - 12; z <= Z + 12; z++) {
        g.w.put({x, h, z}, Concrete);
        for (int y = h + 1; y <= h + 12; y++)
          g.w.put({x, y, z}, Air);
      }
    for (int y = h + 1; y <= h + 6; y++)
      g.w.put({X + 4, y, Z}, Concrete);
    g.w.put({X + 4, h + 7, Z}, Water);
    for (int x = X - 9; x <= X - 5; x++) // the pool: 5 x 5, two deep
      for (int z = Z - 2; z <= Z + 2; z++) {
        g.w.put({x, h - 3, z}, Concrete);
        for (int y = h - 2; y <= h; y++)
          g.w.put({x, y, z}, y == h && (x == X - 9 || x == X - 5 ||
                                        z == Z - 2 || z == Z + 2)
                                 ? Concrete
                                 : Water);
      }
    for (int i = 1; i <= 60; i++)
      g.w.flowWater(i * TicksPerSecond / 4);
    p.x = X - 1.5, p.z = Z + 11.5, p.y = h + 4;
    p.in.yaw = .1;
    p.in.pitch = -.3;
    if (scene == "pool") // standing in the pool, under water
      p.x = X - 6.5, p.z = Z + .5, p.y = h - 2, p.in.pitch = .1;
    g.clock = 2400;
  }
  if (scene == "moon" || scene == "sky" || scene == "sunset") {
    p.creative = true;
    p.y = 25;
    p.in.pitch = scene == "sky" ? 1.52 : .39;
    g.clock = scene == "moon" ? 36000 : scene == "sky" ? 2400 : 16200;
    if (scene == "sunset")
      p.in.yaw = 1.4;
  }
  // Sky Front and Atlas start beside the airships.
  bool newFleet =
      (l.choice == "--front" || l.choice == "--atlas") && s.firstVisit;
  bool airshipScene = scene == "airship" || scene == "helm" ||
                      scene == "chase" || scene == "deck" ||
                      scene == "cannon" || scene == "crew";
  if (newFleet || airshipScene)
    for (auto &ship : g.w.ships)
      ship.built = true; // these presets and scenes are about airships
  if (newFleet || airshipScene) {
    p.creative = true;
    p.x = .5;
    p.z = newFleet ? 5 : 20;
    p.y = newFleet ? 25 : 32;
    p.in.pitch = newFleet ? .55 : .16;
    g.clock = 2150;
    if (scene != "airship" && !newFleet) {
      p.z = 5;
      p.in.action = Action::Helm; // board the airship right away
      p.step(g.w, g.people);
      // helm/chase: at the wheel. cannon: at a starboard gun. deck and
      // crew: walking aft of the cockpit (crew: seen from behind).
      p.station = scene == "cannon"                     ? 2
                  : scene == "helm" || scene == "chase" ? Deck::Helm
                                                        : -1;
      p.deck = p.station >= 0
                   ? Point{Deck::posts[p.station].x, Deck::Floor,
                           Deck::posts[p.station].z}
                   : Point{.4, Deck::Floor, scene == "crew" ? -.5 : 4};
      p.in.yaw = scene == "chase"    ? .67
                 : scene == "cannon" ? 1.75
                 : scene == "crew"   ? 2.6
                                     : 0;
      p.in.pitch = scene == "cannon" ? -.18 : scene == "crew" ? -.2 : -.12;
      p.placeAboard(g.w);
    }
  }
  if (scene == "snow" || scene == "desert" || scene == "mountains" ||
      scene == "meadow") {
    p.creative = true;
    p.x = scene == "desert" ? 134 : scene == "mountains" ? -164 : 0;
    p.z = scene == "snow"        ? -134
          : scene == "meadow"    ? 178
          : scene == "mountains" ? 42
                                 : 14;
    p.y = scene == "mountains" ? 45
          : scene == "desert"  ? 25
          : scene == "snow"    ? 36
                               : 32;
    p.in.pitch = scene == "mountains" ? -.11 : -.27;
    g.clock = 3800;
  }
  if (scene == "grove" || scene == "sequoia" || scene == "flowers") {
    p.creative = true;
    p.x = scene == "flowers" ? 151 : scene == "grove" ? -159.5 : -157;
    p.z = scene == "flowers" ? 163 : scene == "grove" ? -144 : -147;
    p.y = g.w.height(floor(p.x), floor(p.z)) + (scene == "sequoia" ? 8 : 2);
    p.in.yaw = scene == "sequoia" ? 1.45 : 0;
    p.in.pitch = scene == "grove" ? .16 : scene == "flowers" ? -.18 : .46;
    g.clock = 2800;
  }
  // Terrain 7: the south coast, an island, and the marsh and savanna.
  if (scene == "beach" || scene == "island" || scene == "sea" ||
      scene == "marsh" || scene == "savanna") {
    p.creative = true;
    struct View {
      double x, z, up, yaw, pitch;
    };
    View v = scene == "beach"    ? View{2, 368, 2.5, 0, -.06}
             : scene == "island" ? View{254, 350, 3, 4.71, -.08}
             : scene == "sea"    ? View{2, 322, 12, 3.14, -.3}
             // marsh pools, then savanna acacias
             : scene == "marsh" ? View{-146, 172, 7, 0, -.35}
                                : View{160, -150, 1.5, .4, -.08};
    p.x = v.x, p.z = v.z;
    p.y = max(WaterLevel, g.w.relief(floor(v.x), floor(v.z))) + v.up;
    p.in.yaw = v.yaw;
    p.in.pitch = v.pitch;
    g.clock = 2800;
  }
  // Terrain 10: a street crossing in the nearest ruined city (city), the
  // same from 30 m up (skyline), and a parked tank (tank, tank-drive).
  if (scene == "warden" || scene == "city" || scene == "skyline" ||
      scene == "tank" || (scene == "tank-drive" || scene == "tank-sight")) {
    p.creative = true;
    bool found = false;
    for (int r = 0; r < 40 && !found; r++)
      for (int i = -r; i <= r && !found; i++)
        for (int j = -r; j <= r && !found; j++) {
          if (max(abs(i), abs(j)) != r)
            continue;
          int x = i * CityBlock + CityStreet / 2,
              z = j * CityBlock + CityStreet / 2;
          Point tank;
          double heading;
          if (!g.w.paved(x, z) || !g.w.paved(x + 2 * CityBlock, z) ||
              ((scene == "tank" ||
                (scene == "tank-drive" || scene == "tank-sight")) &&
               !g.w.parkedTankAt(i, j, tank, heading)))
            continue;
          // The street views want a tall tower on the lot ahead.
          bool tower = scene != "city" && scene != "skyline";
          for (int u = CityStreet; u < CityBlock && !tower; u += 2)
            for (int v = CityStreet; v < CityBlock && !tower; v += 2)
              tower = g.w.get({x - CityStreet / 2 + CityBlock + u, 36,
                               z - CityStreet / 2 + v}) != Air;
          if (!tower)
            continue;
          found = true;
          p.x = x + .5, p.z = z + .5;
          p.y = CityLevel + (scene == "skyline" ? 30 : 1);
          p.in.yaw = 1.5708;
          p.in.pitch = scene == "skyline" ? -.45 : .22;
          if (scene == "warden") {
            p.x = x + .5;
            p.z = z + 18.5;
            for (int dx = -4; dx < 4; dx++)
              for (int dz = 6; dz <= 19; dz++)
                for (int y = 18; y <= 21; y++)
                  g.w.put({x + dx, y, z + dz}, Air);
            p.in.yaw = .135;
            p.in.pitch = -.02;
            p.creative = false;
            for (int i = -1; i <= 1; i++) {
              auto &r = g.w.walkers[{x + 3 * i, 18, z + 10}];
              r.x = x + .5 + i * 2.6;
              r.z = z + 9.5 - abs(i);
              r.kind = i < 0   ? Walker::Arc
                       : i > 0 ? Walker::Brute
                               : Walker::Patrol;
              r.heading = -i * .35;
              r.lock = 45;
              r.alert = true;
            }
          }
          if (scene == "tank") {
            // Stand off the tank's side, looking at it.
            p.x = tank[0] - 7 * cos(heading + .6);
            p.z = tank[2] - 7 * sin(heading + .6);
            p.in.yaw = atan2(tank[0] - p.x, -(tank[2] - p.z));
            p.in.pitch = -.2;
          }
          if ((scene == "tank-drive" ||
               scene == "tank-sight")) { // inside, turret a little to the right
            g.w.claimTank({i, j, 0})->turret = .5;
            p.inTank = true;
            p.driving = {i, j, 0};
            p.x = tank[0], p.y = tank[1] + .3, p.z = tank[2];
            p.in.yaw = .5;
            p.in.pitch = .05;
            p.creative = false;
          }
        }
    g.clock = 2800;
  }
  if (scene == "wreck") {
    double nearest = 1e9;
    for (int i = -12; i < 12; i++)
      for (int j = -12; j < 12; j++) {
        auto site = g.w.wreckSite(i, j);
        auto [x, y, z] = site;
        if (site == noPin || hypot(x, z) >= nearest)
          continue;
        nearest = hypot(x, z);
        bool across = g.w.wreckRunsNorth(x, z);
        p.creative = true;
        p.x = x + .5 + (across ? 18 : -8);
        p.z = z + .5 + (across ? -8 : 18);
        p.y = y + 13;
        p.in.yaw = atan2(x + .5 - p.x, p.z - z - .5);
        p.in.pitch = -.51;
        g.clock = 2100;
      }
  }
  // Terrain 11: a front line in the nearest burnt forest. burnt: from just
  // above the parapet, out over no-man's land. trench: down in the trench.
  // Terrain 13: a bunker on the nearest fortified beach, seen from the
  // sand in front of it (beachhead) or from inside, out to sea (casemate).
  if (scene == "beachhead" || scene == "casemate") {
    p.creative = true;
    bool found = false;
    for (int r = 0; r < 120 && !found; r++)
      for (int i = -r; i <= r && !found; i++)
        for (int j = -r; j <= r && !found; j++) {
          if (max(abs(i), abs(j)) != r)
            continue;
          int x = 4 * i, z = 4 * j;
          if (!g.w.fortified(x, z))
            continue;
          // A bunker's gun barrel: Hull with Concrete behind it.
          for (int dx = 0; dx < 4 && !found; dx++)
            for (int dz = 0; dz < 4 && !found; dz++)
              for (int y = int(WaterLevel); y < WaterLevel + 12 && !found;
                   y++) {
                Cell c{x + dx, y, z + dz};
                if (g.w.get(c) != Hull)
                  continue;
                for (auto [fx, fz] : {pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                  // The barrel's tip: Hull behind, air in front, and the
                  // bunker's wall 4 cells back.
                  if (found || g.w.get({c[0] + fx, y, c[2] + fz}) ||
                      g.w.get({c[0] - 4 * fx, y + 1, c[2] - 4 * fz}) !=
                          Concrete)
                    continue;
                  found = true;
                  double face = atan2(fx, -fz); // where the gun points
                  if (scene == "beachhead") {
                    p.x = c[0] + .5 + 16 * fx + 5 * fz;
                    p.z = c[2] + .5 + 16 * fz - 5 * fx;
                    p.y = g.w.height(floor(p.x), floor(p.z)) + 1.5;
                    p.in.yaw = atan2(c[0] + .5 - p.x, -(c[2] + .5 - p.z));
                    p.in.pitch = .02;
                  } else {
                    p.x = c[0] + .5 - 7 * fx + .9 * fz;
                    p.z = c[2] + .5 - 7 * fz - .9 * fx;
                    p.y = y - 1;
                    p.in.yaw = face;
                    p.in.pitch = .02;
                  }
                }
              }
        }
    g.clock = 2800;
  }
  if (scene == "burnt" || scene == "trench") {
    p.creative = true;
    bool found = false;
    for (int r = 0; r < 260 && !found; r++)
      for (int i = -r; i <= r && !found; i++)
        for (int j = -r; j <= r && !found; j++) {
          if (max(abs(i), abs(j)) != r)
            continue;
          int x = 2 * i, z = 2 * j;
          if (g.w.biome(x, z) != Biome::Burnt)
            continue;
          int h = g.w.height(x, z);
          if (g.w.get({x, h + 1, z}) != Sandbag)
            continue;
          // The trench beside it: dug out two deep.
          for (auto [dx, dz] : {pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            int tx = x - dx, tz = z - dz, th = g.w.height(tx, tz);
            if (found || g.w.get({tx, th, tz}) || g.w.get({tx, th - 1, tz}))
              continue;
            found = true;
            double facing = atan2(dx, -dz); // toward the parapet
            p.x = tx + .5, p.z = tz + .5;
            if (scene == "burnt") {
              p.y = h + .6;
              p.in.yaw = facing;
              p.in.pitch = -.12;
            } else { // along the trench
              p.y = th - 1;
              p.in.yaw = facing + 1.5708;
              p.in.pitch = .05;
            }
          }
        }
    g.clock = 2800;
  }
  if (scene == "stag") {
    p.creative = true;
    p.x = 9;
    p.z = -4;
    p.y = g.w.height(9, -4) + 1;
    p.in.yaw = 1.96;
    p.in.pitch = -.13;
    g.clock = 0;
  }
}

void startLocalGame(Game &g, unique_ptr<Store> &db, const Launch &l,
                    const Scenario &s, const string &id) {
  db = make_unique<Store>(s.file, g, l.seed, true);
  auto &p = g.people[id];
  p = db->load(id);
  if (p.aboard >= 0)
    p.disembark(g.w); // never resume mid-flight
  if (s.tutorial && (l.choice != "--relay" || s.firstVisit)) {
    setupRelayYard(g, p, l);
    db->save(g);
  }
  if (s.startFactory) {
    setupFactory(g, p, s.startLab);
    db->save(g);
  }
  if (l.capture &&
      (l.scene == "bench" || l.scene == "sword" || l.scene == "forge")) {
    p.x = p.z = .5;
    p.y = 19;
    p.in.pitch = -.37;
    p.bag[IronOre] = 4;
    p.bag[Sticks] = p.bag[Rock] = 2;
    g.w.put({0, 19, -2}, Bench);
    g.w.put({1, 19, -2}, Forge);
    auto &forge = g.w.machines.at({1, 19, -2});
    forge.input = 6;
    forge.item = Ingot;
    forge.charge = 8;
    forge.active = 1;
    if (l.scene == "sword")
      p.tools |= 1u << int(Tool::Sword);
  }
  if (l.capture && (l.scene == "spear" || l.scene == "self-spear"))
    p.tools |= 1u << int(Tool::Spear);
  if (l.capture &&
      (l.scene == "pick" || l.scene == "hatchet" || l.scene == "mining")) {
    p.x = p.z = .5;
    p.y = 19;
    p.in.pitch = -.37;
    p.bag[Sticks] = 4;
    p.bag[Rock] = 4;
    p.tools |= (1u << int(Tool::IronPick)) | (1u << int(Tool::StoneHatchet));
    g.w.put({0, 19, -2}, Bench);
    g.w.put({-1, 19, -2}, Torch);
    g.w.sunOffset = dayTicks / 2;
  }
  if (l.capture && (l.scene == "spark" || l.scene == "storm-gun" ||
                    l.scene == "front-kit" || l.scene == "turret")) {
    p.x = p.z = .5;
    p.y = 19;
    p.in.pitch = -.37;
    p.bag[Scrap] = 15;
    p.bag[Plate] = 4;
    p.tools |= (1u << int(Tool::SparkPistol)) | (1u << int(Tool::StormCarbine));
    g.w.put({0, 19, -2}, l.scene == "front-kit" ? Bench : GunTurret);
    if (l.scene == "turret")
      p.turret = {0, 19, -2};
    else if (l.scene != "front-kit")
      g.w.machines.at({0, 19, -2}).dir = 1;
  }
  if (l.scene == "impacts") {
    p.x = p.z = .5;
    p.y = 19;
    p.tools |= 1u << int(Tool::AK47);
    for (int x = -3; x <= 3; x++)
      for (int y = 19; y <= 22; y++)
        g.w.put({x, y, -4}, x == -2 ? Plank : Concrete);
    for (double yaw : {-.52, -.28, -.19, -.14, -.06, .11, .16}) {
      p.in.yaw = yaw;
      p.in.pitch = .11 * sin(yaw * 14);
      p.toolDelay = 0;
      p.fieldAction(g.w, Action::AK47);
    }
    p.in.yaw = p.in.pitch = 0;
  }
  if (l.scene == "pit")
    digTestPit(g, p);
  g.w.raids = l.choice == "--front" || l.scene == "airship"; // Sky Front
  placeCamera(g, p, l, s);
  if (l.scene == "campfire")
    lightCampfire(g, p);
  if (l.scene == "herd")
    watchHerd(g, p);
  while (p.blocked(g.w)) // never start inside a wall
    p.y++;
}
