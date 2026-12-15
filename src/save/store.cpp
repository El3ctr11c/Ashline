#include "sim/airship.hpp"
#include "sim/flight.hpp"
#include "sim/game.hpp"
using namespace std;
string state(const string &id, const Player &p) {
  ostringstream s;
  s << setprecision(17) << id << " " << p.x << " " << p.y << " " << p.z << " "
    << p.in.yaw << " " << p.in.pitch;
  for (int i = 0; i <= Sand; i++)
    s << " " << p.bag[i];
  s << " S1 " << p.health << " " << p.food << " " << p.water << " " << p.energy
    << " " << p.berries << " " << p.seeds << " " << p.flask << " " << p.deaths
    << " " << p.rest << " " << p.notice << " " << p.vy << " M1 " << p.bag[Ingot]
    << " " << p.bag[Plate] << " C1 " << p.creative << " " << p.serial << " "
    << int(p.fx) << " " << p.impact[0] << " " << p.impact[1] << " "
    << p.impact[2] << " " << p.lead[0] << " " << p.lead[1] << " " << p.lead[2]
    << " " << p.feedback << " H1 " << p.meat << " " << p.meals << " D1 "
    << p.aboard;
  // B2: the rest of the bag, as "count id amount id amount ...".
  vector<int> more;
  for (int b = Generator; b < Count; b++)
    if (b != Ingot && b != Plate && p.bag[b])
      more.push_back(b);
  // Written only when needed, so older lines stay the same. Each later tag
  // needs the ones before it.
  bool aboard = p.aboard >= 0 || p.inTank;
  if (!more.empty() || p.tools || p.in.avatar || aboard) {
    s << " B2 " << more.size();
    for (int b : more)
      s << " " << b << " " << p.bag[b];
  }
  if (p.tools || p.in.avatar || aboard)
    s << " T1 " << p.tools;
  if (p.in.avatar || aboard)
    s << " A1 " << p.in.avatar;
  if (aboard) // F1: the station and where on the deck
    s << " F1 " << p.station << " " << p.deck[0] << " " << p.deck[1] << " "
      << p.deck[2];
  if (p.inTank) // V1: the tank being driven
    s << " V1 " << p.driving[0] << " " << p.driving[1] << " " << p.driving[2];
  return s.str();
}
bool readState(istream &s, string &id, Player &p) {
  p.inTank = false; // unless the line ends with V1
  s >> id >> p.x >> p.y >> p.z >> p.in.yaw >> p.in.pitch;
  for (int i = 0; i <= Sand; i++)
    s >> p.bag[i];
  if (!s)
    return false;
  if (s.eof())
    return true; // Original profiles end after the ten inventory slots.
  string version;
  if (!(s >> version) || version != "S1")
    return false;
  if (!(s >> p.health >> p.food >> p.water >> p.energy >> p.berries >>
        p.seeds >> p.flask >> p.deaths >> p.rest >> p.notice >> p.vy))
    return false;
  if (s.eof())
    return true;
  if (!(s >> version >> p.bag[Ingot] >> p.bag[Plate]) || version != "M1")
    return false;
  if (s.eof())
    return true;
  int fx;
  if (!(s >> version >> p.creative >> p.serial >> fx >> p.impact[0] >>
        p.impact[1] >> p.impact[2]) ||
      version != "C1")
    return false;
  p.fx = Cue(fx);
  if (s.eof())
    return true;
  if (!(s >> p.lead[0] >> p.lead[1] >> p.lead[2] >> p.feedback))
    return false;
  if (!s.eof() && (!(s >> version >> p.meat >> p.meals) || version != "H1"))
    return false;
  if (s.eof())
    return true;
  if (!(s >> version >> p.aboard) || version != "D1" || p.aboard < -1 ||
      p.aboard >= 2)
    return false;
  if (s.eof())
    return true;
  int n;
  if (!(s >> version >> n) || version != "B2" || n < 0 || n > Count)
    return false;
  for (int i = 0; i < n; i++) {
    int b, amount;
    if (!(s >> b >> amount) || b < 0 || b >= Count)
      return false;
    p.bag[b] = amount;
  }
  if (!s.eof() && (!(s >> version >> p.tools) || version != "T1"))
    return false;
  if (!s.eof() && (!(s >> version >> p.in.avatar) || version != "A1"))
    return false;
  if (!s.eof() &&
      (!(s >> version >> p.station >> p.deck[0] >> p.deck[1] >> p.deck[2]) ||
       version != "F1" || p.station < -1 || p.station > Deck::Cannons ||
       abs(p.deck[0]) > Deck::HalfBeam || abs(p.deck[2]) > Deck::HalfLength ||
       p.deck[1] < Deck::Floor || p.deck[1] > 0))
    return false;
  if (!s.eof()) {
    if (!(s >> version >> p.driving[0] >> p.driving[1] >> p.driving[2]) ||
        version != "V1")
      return false;
    p.inTank = true;
  }
  if (p.aboard < 0)
    p.station = -1;
  return true;
}
void Store::sql(string query) {
  if (sqlite3_exec(db, query.c_str(), nullptr, nullptr, nullptr) != SQLITE_OK)
    throw runtime_error(sqlite3_errmsg(db));
}
Store::Store(string file, Game &g, int seed, bool solo) : solo(solo) {
  if (sqlite3_open(file.c_str(), &db))
    throw runtime_error("Cannot open world");
  // Keep original saves on their terrain generator to preserve excavation
  // sites.
  sql("CREATE TABLE IF NOT EXISTS terrain_version(v INTEGER);"
      "INSERT INTO terrain_version SELECT CASE WHEN EXISTS(SELECT 1 FROM "
      "sqlite_master WHERE type='table' AND name='meta') THEN 1 ELSE 13 END "
      "WHERE NOT EXISTS(SELECT 1 FROM terrain_version)");
  if (sqlite3_exec(
          db, "SELECT v FROM terrain_version",
          [](void *d, int, char **v, char **) {
            static_cast<World *>(d)->groves = atoi(v[0]) >= 6;
            static_cast<World *>(d)->coasts = atoi(v[0]) >= 7;
            static_cast<World *>(d)->climate = atoi(v[0]) >= 8;
            static_cast<World *>(d)->tallPines = atoi(v[0]) >= 9;
            static_cast<World *>(d)->cities = atoi(v[0]) >= 10;
            static_cast<World *>(d)->wrecks = atoi(v[0]) >= 12;
            static_cast<World *>(d)->burnt = atoi(v[0]) >= 11;
            static_cast<World *>(d)->warZones = atoi(v[0]) >= 13;
            static_cast<World *>(d)->richTerrain = atoi(v[0]) >= 5;
            static_cast<World *>(d)->varied = atoi(v[0]) >= 4;
            static_cast<World *>(d)->biomes = atoi(v[0]) >= 3;
            static_cast<World *>(d)->rivers = atoi(v[0]) >= 2;
            return 0;
          },
          &g.w, nullptr))
    throw runtime_error("Unknown terrain version");
  sql("PRAGMA journal_mode=WAL;CREATE TABLE IF NOT EXISTS meta(seed,t);CREATE "
      "TABLE IF NOT EXISTS players(id TEXT PRIMARY KEY,data);CREATE TABLE IF "
      "NOT EXISTS edits(x,y,z,b,PRIMARY KEY(x,y,z));INSERT INTO meta SELECT " +
      to_string(seed) + ",0 WHERE NOT EXISTS(SELECT 1 FROM meta)");
  if (sqlite3_exec(
          db, "SELECT * FROM meta",
          [](void *d, int, char **v, char **) {
            auto &g = *(Game *)d;
            g.w.seed = stoi(v[0]);
            g.clock = stoi(v[1]);
            return 0;
          },
          &g, nullptr) ||
      sqlite3_exec(
          db, "SELECT * FROM edits",
          [](void *d, int, char **v, char **) {
            ((World *)d)
                ->setEdit({stoi(v[0]), stoi(v[1]), stoi(v[2])}, stoi(v[3]));
            return 0;
          },
          &g.w, nullptr))
    throw runtime_error("World read failed");
  sql("CREATE TABLE IF NOT EXISTS machines(x,y,z,data TEXT,PRIMARY "
      "KEY(x,y,z))");
  if (sqlite3_exec(
          db, "SELECT data FROM machines",
          [](void *d, int, char **v, char **) {
            istringstream in(v[0]);
            return readMachine(in, *static_cast<World *>(d)) ? 0 : 1;
          },
          &g.w, nullptr))
    throw runtime_error("Invalid machine save");
  if (solo) {
    sql("CREATE TABLE IF NOT EXISTS daylight(id INTEGER PRIMARY KEY, "
        "offset_ticks)");
    if (sqlite3_exec(
            db, "SELECT offset_ticks FROM daylight WHERE id=1",
            [](void *d, int, char **v, char **) {
              static_cast<World *>(d)->sunOffset = atoi(v[0]);
              return 0;
            },
            &g.w, nullptr))
      throw runtime_error("Cannot read daylight setting");
  }
  g.w.time = g.clock;
  // Custom maps (exportMap) carry their own spawn point.
  sql("CREATE TABLE IF NOT EXISTS map_spawn(x,y,z)");
  if (sqlite3_exec(
          db, "SELECT x,y,z FROM map_spawn LIMIT 1",
          [](void *d, int, char **v, char **) {
            auto &at = *static_cast<Point *>(d);
            for (int i = 0; i < 3; i++)
              at[i] = clamp(atof(v[i]), -1e6, 1e6);
            return 0;
          },
          &spawn, nullptr))
    throw runtime_error("Cannot read spawn point");
  g.w.spawn = spawn;
  sql("CREATE TABLE IF NOT EXISTS fleet(id INTEGER PRIMARY KEY,data TEXT)");
  if (g.w.richTerrain) // airships are built, not found (the save may say more)
    for (auto &ship : g.w.ships)
      ship.built = false;
  if (sqlite3_exec(
          db, "SELECT data FROM fleet WHERE id=1",
          [](void *d, int, char **v, char **) {
            istringstream s(v[0]);
            return readFleet(s, *static_cast<World *>(d)) ? 0 : 1;
          },
          &g.w, nullptr))
    throw runtime_error("Invalid fleet");
  sql("CREATE TABLE IF NOT EXISTS tanks(id INTEGER PRIMARY KEY,data TEXT)");
  if (sqlite3_exec(
          db, "SELECT data FROM tanks WHERE id=1",
          [](void *d, int, char **v, char **) {
            istringstream s(v[0]);
            return readTanks(s, *static_cast<World *>(d)) ? 0 : 1;
          },
          &g.w, nullptr))
    throw runtime_error("Invalid tanks");
  sql("CREATE TABLE IF NOT EXISTS fauna(id INTEGER PRIMARY KEY, data TEXT)");
  if (sqlite3_exec(
          db, "SELECT data FROM fauna WHERE id=1",
          [](void *d, int, char **v, char **) {
            istringstream s(v[0]);
            return readWildlife(s, *static_cast<World *>(d)) ? 0 : 1;
          },
          &g.w, nullptr))
    throw runtime_error("Invalid animal state");
  if (solo &&
      sqlite3_exec(
          db, "SELECT data FROM fauna WHERE id=2",
          [](void *d, int, char **v, char **) {
            if (!v[0])
              return 1;
            istringstream in(v[0]);
            Cell home{0, 18, 0};
            Walker r;
            r.hp = 0;
            // Earlier wrecks only moved along Z on their home lane.
            bool roaming = in.peek() == 'W';
            if (roaming)
              in.get();
            while (in >> home[0] >> home[2] >> r.z >> r.down >> r.salvaged) {
              r.x = home[0] + .5;
              if (roaming && !(in >> r.x))
                return 1;
              if (!isfinite(r.z) || !isfinite(r.x) || abs(r.x) > 1e8 ||
                  abs(r.z) > 1e8 || r.down < 0 || r.down >= dayTicks)
                return 1;
              static_cast<World *>(d)->walkers.emplace(home, r);
            }
            return in.eof() ? 0 : 1;
          },
          &g.w, nullptr))
    throw runtime_error("Invalid patrol wrecks");
  for (auto &[pos, b] : g.w.edits)
    if (isMachine(b) && !g.w.machines.contains(pos))
      throw runtime_error("Missing machine state");
    else if (b == Sprout || b == Growing)
      g.w.growing.insert(pos);
}
Player Store::load(string id) {
  Player p;
  p.x = spawn[0], p.y = spawn[1], p.z = spawn[2];
  p.in.pitch = .075;
  sqlite3_stmt *s = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT data FROM players WHERE id=?", -1, &s,
                         nullptr))
    throw runtime_error("Profile query failed");
  sqlite3_bind_text(s, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  int rc = sqlite3_step(s);
  if (rc == SQLITE_ROW) {
    istringstream in((const char *)sqlite3_column_text(s, 0));
    if (!readState(in, id, p))
      rc = SQLITE_ERROR;
  }
  sqlite3_finalize(s);
  if (rc != SQLITE_ROW && rc != SQLITE_DONE)
    throw runtime_error("Profile read failed");
  p.lead = noPin;
  p.feedback = 0;
  return p;
}
void Store::exportMap(const string &file, Point at) {
  // VACUUM INTO writes a compact copy of the whole database.
  char *q = sqlite3_mprintf("VACUUM INTO %Q", file.c_str());
  string copy = q;
  sqlite3_free(q);
  sql(copy);
  sqlite3 *map = nullptr;
  if (sqlite3_open(file.c_str(), &map) != SQLITE_OK) {
    sqlite3_close(map);
    throw runtime_error("Cannot write map");
  }
  // A map has no characters (each player starts fresh at its spawn) and
  // no solo-only settings.
  ostringstream s;
  s << setprecision(17) << "PRAGMA journal_mode=DELETE;"
    << "DELETE FROM players;DELETE FROM fauna WHERE id=2;DROP TABLE IF EXISTS "
       "daylight;"
    << "DELETE FROM map_spawn;INSERT INTO map_spawn VALUES(" << at[0] << ","
    << at[1] << "," << at[2] << ")";
  int rc = sqlite3_exec(map, s.str().c_str(), nullptr, nullptr, nullptr);
  sqlite3_close(map);
  if (rc != SQLITE_OK)
    throw runtime_error("Cannot write map");
}
void Store::save(Game &g) {
  sql("BEGIN IMMEDIATE");
  sql("REPLACE INTO fleet VALUES(1,'" + fleetState(g.w) + "')");
  sql("REPLACE INTO tanks VALUES(1,'" + tankState(g.w) + "')");
  if (solo)
    sql("REPLACE INTO daylight VALUES(1," + to_string(g.w.sunOffset) + ")");
  sql("UPDATE meta SET t=" + to_string(g.clock));
  for (auto &[pos, b] : g.w.pendingEdits) {
    auto [x, y, z] = pos;
    sql("REPLACE INTO edits VALUES(" + to_string(x) + "," + to_string(y) + "," +
        to_string(z) + "," + to_string(b) + ")");
  }
  for (Cell p : g.w.machineChanges) {
    auto [x, y, z] = p;
    if (g.w.machines.contains(p))
      sql("REPLACE INTO machines VALUES(" + to_string(x) + "," + to_string(y) +
          "," + to_string(z) + ",'" + machineState(p, g.w.machines.at(p)) +
          "')");
    else
      sql("DELETE FROM machines WHERE x=" + to_string(x) +
          " AND y=" + to_string(y) + " AND z=" + to_string(z));
  }
  for (auto &[id, p] : g.people) {
    char *q = sqlite3_mprintf("REPLACE INTO players VALUES(%Q,%Q)", id.c_str(),
                              state(id, p).c_str());
    string query(q);
    sqlite3_free(q);
    sql(query);
  }
  if (solo) {
    ostringstream out;
    out << "W " << setprecision(16);
    for (auto &[home, r] : g.w.walkers)
      if (!r.hp)
        out << home[0] << " " << home[2] << " " << r.z << " " << r.down << " "
            << r.salvaged << " " << r.x << " ";
    sql("REPLACE INTO fauna VALUES(2,'" + out.str() + "')");
  }
  if (g.w.faunaChanged)
    sql("REPLACE INTO fauna VALUES(1,'" + wildlifeState(g.w) + "')");
  sql("COMMIT");
  g.w.faunaChanged = false;
  g.w.pendingEdits.clear();
  g.w.machineChanges.clear();
}

string machineState(Cell p, const Machine &m) {
  ostringstream s;
  s << p[0] << " " << p[1] << " " << p[2] << " " << m.type << " " << m.dir
    << " " << m.input << " " << m.item << " " << m.stock << " " << m.charge
    << " " << m.active;
  if (!m.sources.empty()) {
    s << " " << m.sources.size() << " " << m.enabled;
    for (auto v : m.sources)
      s << " " << v[0] << " " << v[1] << " " << v[2];
    if (m.loneB)
      s << " B";
  }
  return s.str();
}
bool readMachine(istream &s, World &w) {
  Cell p;
  Machine m;
  if (!(s >> p[0] >> p[1] >> p[2] >> m.type >> m.dir >> m.input >> m.item >>
        m.stock >> m.charge >> m.active))
    return false;
  if (m.type == Forge && ((m.stock || m.input) && !forgeOre(m.item)))
    return false;
  if (!isMachine(m.type) || w.get(p) != m.type || m.dir < 0 || m.dir > 3 ||
      m.input < 0 || m.input > 16 || m.stock < 0 || m.stock > 64 ||
      (m.stock && !isMaterial(m.item)) || m.charge < 0 || m.charge > 120)
    return false;
  if (!s.eof()) {
    int n;
    if (!(s >> n >> m.enabled) || n < 0 || n > 2)
      return false;
    for (int i = 0; i < n; i++) {
      Cell src;
      if (!(s >> src[0] >> src[1] >> src[2]))
        return false;
      m.sources.push_back(src);
    }
    if (!s.eof()) {
      string pin;
      if (!(s >> pin) || pin != "B" || n != 1 || m.type != Logic)
        return false;
      m.loneB = true;
    }
  }
  w.machines[p] = m;
  return true;
}

string wildlifeState(const World &w) {
  ostringstream s;
  s << setprecision(16) << w.fallen.size();
  for (auto &[id, v] : w.fallen) {
    for (int n : id)
      s << " " << n;
    for (double x : v.feet)
      s << " " << x;
    s << " " << v.since << " " << v.taken;
  }
  // W: animals that are hurt (and so maybe panicking), with their health.
  s << " W " << w.wounds.size();
  for (auto &[id, v] : w.wounds) {
    for (int n : id)
      s << " " << n;
    s << " " << v.health << " " << v.since << " " << v.fromX << " " << v.fromZ;
  }
  return s.str();
}
bool readWildlife(istream &s, World &w) {
  size_t n;
  if (!(s >> n) || n > 100000)
    return false;
  map<Cell, Fallen> saved;
  for (size_t i = 0; i < n; i++) {
    Cell id;
    Fallen v;
    if (!(s >> id[0] >> id[1] >> id[2] >> v.feet[0] >> v.feet[1] >> v.feet[2] >>
          v.since >> v.taken))
      return false;
    saved[id] = v;
  }
  map<Cell, Wound> hurt;
  string tag;
  if (s >> tag) { // older saves end here
    if (tag != "W" || !(s >> n) || n > 100000)
      return false;
    for (size_t i = 0; i < n; i++) {
      Cell id;
      Wound v;
      if (!(s >> id[0] >> id[1] >> id[2] >> v.health >> v.since >> v.fromX >>
            v.fromZ) ||
          !(v.health > 0 && v.health <= 10))
        return false;
      hurt[id] = v;
    }
  }
  w.fallen = move(saved);
  w.wounds = move(hurt);
  return true;
}
