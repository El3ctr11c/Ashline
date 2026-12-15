#include "sim/airship.hpp"
#include "sim/player.hpp"
#include <utility>
using namespace std;
const Recipe recipes[] = {
    {Rock, 4, IronOre, 2, "LOG TO 60 POWER"},
    {Plank, 1, IronOre, 1, "LINK POWER GRIDS"},
    {Plate, 1, IronOre, 2, "STORE 120 POWER"},
    {Ingot, 2, Rock, 4, "EXTRACT ORE BELOW"},
    {Rock, 6, Plank, 2, "POWERED FORGE / ORE TO INGOT / BELT INPUT AND OUTPUT"},
    {Plank, 2, IronOre, 1, "TRANSFER ONE ITEM"},
    {Ingot, 3, Plank, 2, "2 INGOTS TO PLATE"},
    {Plank, 4, Rock, 1, "STORE 64 OF ONE ITEM"},
    {},
    {},
    {Plate, 2, IronOre, 2, "DAYLIGHT / UP TO 10 POWER"},
    {Plate, 3, Plank, 4, "WIND / 2 TO 8 POWER"},
    {Plank, 1, IronOre, 1, "E TO OPEN OR CLOSE CIRCUIT"},
    {Ingot, 1, IronOre, 2, "Q AND / OR / NOT . USE SWITCHES"},
    {Plate, 1, IronOre, 2, "Q SELECT STEP . E TOGGLE BIT"},
    {Ingot, 1, Rock, 1, "LINK PUMP TO TANK"},
    {Plate, 1, Rock, 4, "STORE 24 WATER / E REFILL"},
    {Plank, 2, Rock, 1, "WALKABLE SLOPE / Q ROTATE"},
    {Plank, 1, Rock, 1, "HALF HEIGHT PLATFORM"},
    {IronOre, 1, Plank, 1, "WIRING TOOL / SIGNAL INDICATOR"},
    {Plank, 2, IronOre, 1, "STACK TWO / E OPEN / Q ROTATE"},
    {Sand, 2, Plank, 1, "WINDOW / Q ROTATE"},
    {Plank, 3, Rock, 1, "E CRAFT AND REST"},
    {}, // coal and copper are mined, not built
    {},
    {Rock, 1, Air, 0, "ROUGH STONE"},
    {Rock, 2, Air, 0, "CUT STONE"},
    {Log, 1, Air, 0, "DARK BEAMS"},
    {Sticks, 3, Air, 0, "STRAW ROOFING"},
    {Sand, 1, Rock, 1, "SMOOTH WHITE WALL"},
    {}, // sticks and stones are picked up
    {},
    {Sticks, 4, Rock, 3, "E ADD FUEL / COOK MEAT / LIGHT"},
    {Plate, 6, Copper, 4, "FEED 24 PLATES BY BELT TO BUILD AN AIRSHIP"},
    {Rock, 6, Plank, 2, "SMELT IRON WITH LOGS OR COAL"},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {}, // Redwood through TankTrap
    {Sticks, 1, Coal, 1, "TORCH / STEADY LIGHT"},
    {},
    {Scrap, 2, Air, 0, "RIVETED AIRSHIP PANEL"},
    {Scrap, 1, Air, 0, "STEEL GRATING"},
    {},
    {},
    {Scrap, 8, Plate, 3, "MANUAL TURRET / E TO CONTROL"},
    {}, // Electronics
    {}, // Water: poured from a flask
    {}, // Falling
    {}, // Flow1..Flow7
    {},
    {},
    {},
    {},
    {},
    {}};
static_assert(std::size(recipes) == Count - Generator,
              "every block from Generator on needs a recipe entry");
const Recipe &recipeFor(int id) {
  static constexpr Recipe tools[] = {
      {Rock, 2, Sticks, 1, "STONE SWORD / REUSABLE"},
      {Rock, 3, Sticks, 2, "MINE ROCK AND ORE"},
      {Ingot, 3, Sticks, 2, "MINE ROCK AND ORE FASTER"},
      {Rock, 2, Sticks, 2, "CHOP WOOD"},
      {Ingot, 2, Sticks, 2, "CHOP WOOD FASTER"},
      {Scrap, 3, Copper, 1, "SPARK PISTOL / SINGLE SHOT"},
      {Scrap, 6, Ingot, 2, "STORM CARBINE / HOLD LMB"},
      {Scrap, 8, Plate, 2, "AK-47 / AUTOMATIC"}};
  if (id <= item(Tool::StoneSword) && id >= item(Tool::AK47))
    return tools[item(Tool::StoneSword) - id];
  static constexpr Recipe sword{IronOre, 3, Air, 0, "IRON SWORD / REUSABLE"};
  if (id == item(Tool::Sword))
    return sword;
  static constexpr Recipe spear{Sticks, 2, Rock, 1, "HUNT WILDLIFE / REUSABLE"};
  static constexpr Recipe knife{Plank, 1, Rock, 1, "HARVEST MEAT / REUSABLE"};
  static constexpr Recipe wiring{IronOre, 2, Plank, 1,
                                 "CONNECT SIGNAL DEVICES"};
  static constexpr Recipe rifle{Plate, 4, Copper, 2,
                                "HUNTING RIFLE / REUSABLE"};
  if (id == item(Tool::Spear))
    return spear;
  if (id == item(Tool::Knife))
    return knife;
  if (id == item(Tool::Wiring))
    return wiring;
  if (id == item(Tool::Rifle))
    return rifle;
  return recipes[id - Generator];
}
string cost(int type) {
  auto r = recipeFor(type);
  string s = to_string(r.firstCount) + " " + blockNames[r.firstItem];
  if (r.secondCount)
    s += " + " + to_string(r.secondCount) + " " + blockNames[r.secondItem];
  return s;
}
bool hasRecipe(int type) {
  return benchTool(type) || (type >= Generator && type < Count &&
                             recipes[type - Generator].firstCount > 0);
}
bool Player::affordable(int type) const {
  if (!hasRecipe(type))
    return false;
  if (creative)
    return true;
  auto r = recipeFor(type);
  return bag[r.firstItem] >= r.firstCount && bag[r.secondItem] >= r.secondCount;
}
bool Player::facingBench(World &w) const {
  Cell hit, before;
  return aboard < 0 && target(w, hit, before) && w.get(hit) == Bench;
}
bool Player::craft(World &w, int id) {
  // Check the target and materials again on the simulation tick. The bench
  // may have been removed, or the player may have moved since opening it.
  if (creative || !affordable(id) || !facingBench(w))
    return false;
  if (benchTool(id)) {
    if (hasTool(toolFor(id)))
      return false;
    tools |= 1u << int(toolFor(id));
  } else {
    ++bag[id];
  }
  const Recipe &r = recipeFor(id);
  bag[r.firstItem] -= r.firstCount;
  if (r.secondCount)
    bag[r.secondItem] -= r.secondCount;
  emit(Cue::Click, feet());
  return true;
}
// A forge holds one batch at a time. Its saved item is the output type,
// even while all the ore is still waiting to smelt.
struct Smelt {
  int ore, product;
};
static constexpr Smelt smelting[] = {{IronOre, Ingot}};
int forgeOre(int product) {
  for (auto r : smelting)
    if (r.product == product)
      return r.ore;
  return Air;
}
static bool loadForge(Machine &m, int id) {
  if (id == Coal || id == Log) {
    int heat = id == Coal ? 8 : 4;
    if (m.charge + heat > 64)
      return false;
    m.charge += heat;
    return true;
  }
  for (auto r : smelting)
    if (r.ore == id && m.input < 16 &&
        (!(m.input || m.stock) || m.item == r.product)) {
      m.item = r.product;
      ++m.input;
      return true;
    }
  return false;
}

// The fuel or raw material a machine is loaded with by hand (E).
static int feed(int b) {
  return b == Generator  ? Log
         : b == Furnace  ? IronOre
         : b == Press    ? Ingot
         : b == Shipyard ? Plate
         : b == Campfire ? Sticks
                         : Air;
}
// Fuels: everything that burns in a generator or campfire.
static bool isFuel(int item) {
  return item == Log || item == Coal || item == Sticks;
}
static bool insertItem(Machine &m, int item) {
  if (!isMaterial(item))
    return false;
  if (m.type == Crate || m.type == Belt) {
    if (m.stock >= (m.type == Crate ? 64 : 1) || (m.stock && m.item != item))
      return false;
    m.item = item;
    m.stock++;
    return true;
  }
  bool burns = (m.type == Generator || m.type == Campfire) && isFuel(item);
  if ((feed(m.type) != item && !burns) || m.input >= 16)
    return false;
  m.input++;
  return true;
}
void Player::operateMachine(World &w, Cell p, Action action) {
  auto &m = w.machines.at(p);
  if (action == Action::Primary && creative) {
    w.put(p, Air);
    w.checkSupport(p);
    return;
  }
  if (m.type == Forge && action == Action::Rotate) {
    // Upgrade in place only after the player has collected the batch.
    if (!m.input && !m.stock && (creative || bag[Ingot] >= 2)) {
      if (!creative)
        bag[Ingot] -= 2;
      w.put(p, Furnace);
    }
    return;
  }
  if (m.type == Forge && action == Action::Use) {
    if ((creative || (isMaterial(in.slot) && bag[in.slot] > 0)) &&
        loadForge(m, in.slot)) {
      if (!creative)
        --bag[in.slot];
      w.machineChanges.insert(p);
    }
    return;
  }
  if (action == Action::Use && m.type == Bench) {
    energy = 100;
    rest = 0;
  }
  if (action == Action::Rotate && m.type >= Door && m.type <= Bench)
    m.dir = (m.dir + 1) % 4;
  if (action == Action::Use && m.type == Switch)
    m.charge ^= 1;
  if (action == Action::Use && m.type == Sequencer)
    m.charge ^= 1 << m.dir;
  if (action == Action::Use && m.type == Tank) {
    int n = min(m.charge, 3 - flask);
    flask += n;
    m.charge -= n;
  }
  if (action == Action::Rotate && m.type == Logic)
    m.dir = (m.dir + 1) % 3;
  if (action == Action::Primary) { // dismantle: refund the build cost
    auto r = recipes[m.type - Generator];
    if (m.type == GunTurret)
      ++bag[GunTurret];
    else {
      bag[r.firstItem] += r.firstCount;
      bag[r.secondItem] += r.secondCount;
    }
    if (m.stock)
      bag[m.item] += m.stock;
    if (m.input)
      bag[m.type == Forge ? forgeOre(m.item) : feed(m.type)] += m.input;
    w.put(p, Air);
    w.checkSupport(p);
    return;
  }
  if (action == Action::Rotate &&
      (m.type == Belt || m.type == Sequencer || m.type == Ramp))
    m.dir = (m.dir + 1) % 4;
  if (action == Action::Use) {
    int item = m.type == Crate ? in.slot : feed(m.type);
    if (m.type == Generator || m.type == Campfire) // any fuel we carry
      for (int fuel : {Coal, Log, Sticks})
        if (bag[fuel] || creative) {
          item = fuel;
          break;
        }
    if (isMaterial(item) && (creative || bag[item]) && insertItem(m, item) &&
        !creative)
      bag[item]--;
  }
  if (action == Action::Take) {
    if (m.stock) {
      bag[m.item] += m.stock;
      m.stock = 0;
      if (m.type != Forge || !m.input)
        m.item = Air;
    } else if (m.input) {
      bag[m.type == Forge ? forgeOre(m.item) : feed(m.type)] += m.input;
      m.input = 0;
      if (m.type == Forge)
        m.item = Air;
    }
  }
  w.machineChanges.insert(p);
}
static constexpr Cell offsets[] = {{0, 0, -1}, {1, 0, 0}, {0, 0, 1},
                                   {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
static Cell neighbor(Cell p, int dir) {
  for (int d = 0; d < 3; d++)
    p[d] += offsets[dir][d];
  return p;
}
static bool findOre(World &w, Cell p, Cell &ore) {
  for (int y = p[1] - 1; y >= max(1, p[1] - 16); y--)
    for (int i = -2; i <= 2; i++)
      for (int j = -2; j <= 2; j++) {
        ore = {p[0] + i, y, p[2] + j};
        if (w.get(ore) == IronOre)
          return true;
      }
  return false;
}
// Each face-connected component shares a power bus. A producer only burns
// fuel if a consumer or a battery can accept energy.
void World::runFactory(int clock) {
  if (clock % 60 || machines.empty())
    return;
  utilities(clock);
  signals();
  for (auto &[pos, m] : machines)
    if (!m.enabled && m.active) {
      m.active = 0;
      machineChanges.insert(pos);
    }
  auto connected = [](const Machine &m) {
    // Pipes, tanks, building parts and campfires are not electrical.
    if ((m.type >= Pipe && m.type <= Bench) || m.type == Campfire ||
        m.type == Forge || m.type == Torch || m.type == GunTurret || !m.enabled)
      return false;
    if (m.type >= Switch && m.type <= Sequencer)
      return m.active != 0; // a switch only joins grids while on
    return true;
  };
  set<Cell> seen;
  for (auto &[root, unused] : machines) {
    if (!connected(unused) || !seen.insert(root).second)
      continue;
    int renewable = 0;
    vector<Cell> group{root};
    vector<Machine *> generators, batteries;
    for (size_t i = 0; i < group.size(); i++) {
      auto &m = machines.at(group[i]);
      if (m.type == Solar || m.type == Wind)
        renewable += m.charge;
      if (m.type == Generator)
        generators.push_back(&m);
      if (m.type == Battery)
        batteries.push_back(&m);
      for (int d = 0; d < 6; d++) {
        auto q = neighbor(group[i], d);
        if (machines.contains(q) && connected(machines.at(q)) &&
            seen.insert(q).second)
          group.push_back(q);
      }
    }
    int available = renewable;
    for (auto *g : generators)
      available += min(12, g->charge + (g->input ? 60 : 0));
    for (auto *b : batteries)
      available += min(12, b->charge);
    int demand = 0;
    auto use = [&](int n) {
      if (demand + n > available)
        return false;
      demand += n;
      return true;
    };
    // Snapshot outgoing counts so a belt never transports a new arrival twice.
    map<Cell, int> outgoing;
    vector<Machine> previous;
    previous.reserve(group.size());
    for (auto p : group) {
      auto &m = machines.at(p);
      previous.push_back(m);
      m.active = 0;
      outgoing[p] = m.stock;
    }
    for (auto p : group) {
      auto &m = machines.at(p);
      if (m.type != Belt)
        continue;
      bool pushing = outgoing[p] > 0;
      auto from = pushing ? p : neighbor(p, (m.dir + 2) % 4);
      auto to = pushing ? neighbor(p, m.dir) : p;
      if (!outgoing[from] || !machines.contains(to) ||
          !machines.at(to).enabled || demand >= available)
        continue;
      auto &src = machines.at(from);
      auto &dest = machines.at(to);
      if (src.type == Forge || dest.type == Forge ||
          (!pushing && src.type == Belt))
        continue;
      if (insertItem(dest, src.item)) {
        --outgoing[from];
        if (!--src.stock)
          src.item = Air;
        m.active = 1;
        use(1);
      }
    }
    for (auto p : group) {
      auto &m = machines.at(p);
      if (m.stock >= 16)
        continue;
      Cell ore;
      if (m.type == Drill && clock % 180 == 0 && demand + 4 <= available &&
          findOre(*this, p, ore) && use(4)) {
        put(ore, Air);
        m.item = IronOre;
        m.stock++;
        m.active = 1;
      }
      if (m.type == Furnace && m.input && use(3)) {
        m.input--;
        m.item = Ingot;
        m.stock++;
        m.active = 1;
      }
      if (m.type == Shipyard && m.input && m.charge < PlatesPerAirship &&
          use(5)) {
        m.input--;
        m.charge++; // progress: plates worked into the hull
        m.active = 1;
      }
      if (m.type == Shipyard && m.charge >= PlatesPerAirship &&
          launchAirship(p))
        m.charge = 0;
      // A powered shipyard also charges ships moored over it, from the
      // grid's spare power (its generators burn fuel for it).
      if (m.type == Shipyard)
        for (auto &s : ships) {
          int room = int(Deck::capacity(s) - s.power);
          if (s.built && room > 0 &&
              hypot(s.x - p[0] - .5, s.z - p[2] - .5) < 24 && s.y - p[1] < 34 &&
              use(min(12, room))) {
            s.power += min(12, room);
            m.active = 1;
          }
        }
      if (m.type == Press && m.input >= 2 && use(3)) {
        m.input -= 2;
        m.item = Plate;
        m.stock++;
        m.active = 1;
      }
    }
    int room = 0;
    for (auto *b : batteries)
      room += min(12, 120 - b->charge);
    demand -= min(renewable, demand + room);
    for (auto *g : generators) {
      int n = min({12, demand + room, g->charge + (g->input ? 60 : 0)});
      if (n > g->charge) {
        g->input--;
        g->charge += 60;
      }
      g->charge -= n;
      demand -= n;
      g->active = n > 0;
    }
    for (auto *b : batteries) {
      int change =
          clamp(-demand, -min(12, b->charge), min(12, 120 - b->charge));
      b->charge += change;
      demand += change;
      b->active = change != 0;
    }
    for (size_t i = 0; i < group.size(); i++) {
      auto p = group[i];
      auto &m = machines.at(p);
      if (m.type >= Solar && m.type <= Bench)
        m.active = m.type >= Switch || m.charge ? 1 : 0;
      else if (available && m.active == 0)
        m.active = 2;
      if (m != previous[i])
        machineChanges.insert(p);
    }
  }
}
void World::workshop() {
  int line[] = {Drill, Belt, Furnace, Belt, Press, Belt, Crate};
  for (int i = 0; i < 7; i++) {
    Cell p{i - 3, 19, -2};
    put(p, line[i]);
    machines[p].dir = 1;
  }
  put({-3, 19, -3}, Cable);
  put({-3, 19, -4}, Generator);
  machines.at({-3, 19, -4}).input = 12;
  put({-4, 19, -4}, Battery);
  for (int y = 10; y <= 15; y++)
    for (int x = -4; x <= -2; x++)
      put({x, y, -2}, IronOre);
}

// Control blocks bridge power only while their local signal is high.
// A separate pass lets all gates read the same four-step sequencer phase.
bool World::nearLitCampfire(Point at, double range) const {
  for (auto &[p, m] : machines)
    if (m.type == Campfire && m.charge &&
        hypot(p[0] + .5 - at[0], p[1] - at[1], p[2] + .5 - at[2]) <= range)
      return true;
  return false;
}
void World::utilities(int clock) {
  auto signal = [&](const Machine &m) {
    return m.type == Switch ? m.charge != 0
                            : (m.charge & (1 << ((clock / 60) % 4))) != 0;
  };
  set<Cell> wet;
  for (auto &[p, m] : machines) {
    if (m.sources.empty() && !m.enabled) {
      m.enabled = true;
      machineChanges.insert(p);
    }
    if (m.type == Lamp && m.sources.empty() && m.active) {
      m.active = 0;
      machineChanges.insert(p);
    }
    if (m.type == Logic && !m.sources.empty())
      continue;
    if (m.type < Solar)
      continue;
    auto original = m;
    if (m.type == Solar || m.type == Wind) {
      bool sky = true;
      for (int y = p[1] + 1; y < WorldHeight && sky; y++)
        sky = get({p[0], y, p[2]}) == Air;
      m.charge = !sky ? 0
                 : m.type == Solar
                     ? int(round(max(
                           0., 10 * cos(sunTime(clock) * 6.283185307 / 72000))))
                     : int(round(5 + 3 * sin(clock * 6.283185307 / 3600)));
      m.active = m.charge > 0;
    } else if (m.type == Forge) {
      m.active = m.input > 0 && m.charge > 0 && m.stock < 16;
      if (m.active && clock % (3 * TicksPerSecond) == 0) {
        --m.input;
        --m.charge;
        ++m.stock;
      }
    } else if (m.type == Campfire) {
      // charge = seconds of burning left; each fuel item lasts 90 s.
      if (!m.charge && m.input) {
        m.input--;
        m.charge = 90;
      } else if (m.charge)
        m.charge--;
      m.active = m.charge > 0;
    } else if (m.type == Switch || m.type == Sequencer)
      m.active = signal(m);
    else if (m.type == Logic) {
      int high = 0, n = 0;
      for (int i = 0; i < 6; i++) {
        auto it = machines.find(neighbor(p, i));
        if (it == machines.end() ||
            (it->second.type != Switch && it->second.type != Sequencer))
          continue;
        n++;
        high += signal(it->second);
      }
      m.active = n > 0 && (m.dir == 0   ? high == n
                           : m.dir == 1 ? high > 0
                                        : high == 0);
    } else if ((m.type == Pipe || m.type == Tank) && wet.insert(p).second) {
      vector<Cell> nodes{p};
      int supply = 0;
      set<Cell> pumps;
      for (size_t i = 0; i < nodes.size(); i++)
        for (int d = 0; d < 6; d++) {
          Cell q = neighbor(nodes[i], d);
          int b = get(q);
          if (b == Pump)
            pumps.insert(q);
          if ((b == Tank || b == Pipe) && wet.insert(q).second)
            nodes.push_back(q);
        }
      supply = pumps.size();
      for (auto q : nodes) {
        auto &part = machines.at(q);
        auto old = part;
        part.active = !pumps.empty();
        if (part.type == Tank && part.charge < 24 && supply) {
          part.charge++;
          supply--;
        }
        if (old != part)
          machineChanges.insert(q);
      }
    }
    if (m != original)
      machineChanges.insert(p);
  }
}

void World::showcase() {
  workshop();
  for (int x = -7; x <= -4; x++)
    put({x, 19, -3}, Cable);
  put({-7, 20, -3}, Wind);
  put({-5, 20, -3}, Solar);
  put({-6, 20, -3}, Sequencer);
  machines.at({-6, 20, -3}).charge = 5;
  put({-3, 19, -3}, Switch);
  machines.at({-3, 19, -3}).charge = 1;
  for (int x = -1; x <= 1; x++)
    put({x, 19, -4}, Pipe);
  put({2, 19, -4}, Tank);
  put({4, 19, -2}, Ramp);
  put({4, 19, -3}, Slab);
}
