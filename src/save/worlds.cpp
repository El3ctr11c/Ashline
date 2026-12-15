#include "save/worlds.hpp"
#include <charconv>
#include <random>
using namespace std;
int rollSeed() {
  static mt19937 generator(random_device{}());
  return uniform_int_distribution<int>(0, 2147483647)(generator);
}
optional<int> parseSeed(string_view s) {
  if (s.empty())
    return {};
  int seed;
  auto end = s.data() + s.size();
  auto result = from_chars(s.data(), end, seed);
  if (result.ec != errc{} || result.ptr != end)
    return {};
  return seed;
}
bool deleteWorld(const string &file) {
  error_code ec;
  for (string extra : {"-wal", "-shm", "-journal"})
    filesystem::remove(file + extra, ec);
  return filesystem::remove(file, ec) && !ec;
}
// The seed stored in a save or map file, if it is one.
static optional<int> storedSeed(const filesystem::path &path) {
  optional<int> seed;
  sqlite3 *db = nullptr;
  if (sqlite3_open_v2(path.string().c_str(), &db, SQLITE_OPEN_READONLY,
                      nullptr) == SQLITE_OK) {
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT seed FROM meta LIMIT 1", -1, &stmt,
                           nullptr) == SQLITE_OK &&
        sqlite3_step(stmt) == SQLITE_ROW)
      seed = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
  }
  sqlite3_close(db);
  return seed;
}
vector<SavedWorld> savedWorlds(const filesystem::path &root) {
  vector<SavedWorld> saves;
  error_code ec;
  for (auto &entry : filesystem::directory_iterator(root, ec)) {
    auto path = entry.path();
    string stem = path.stem().string();
    if (!stem.starts_with("world-") || path.extension() != ".db" ||
        !entry.is_regular_file(ec))
      continue;
    string number = stem.substr(6);
    if (!parseSeed(number))
      continue;
    if (auto seed = storedSeed(path))
      saves.push_back({"WORLD " + number, path.string(), *seed});
  }
  sort(saves.begin(), saves.end(),
       [](auto &a, auto &b) { return a.name > b.name; });
  return saves;
}

// --- Custom maps -------------------------------------------------------------

// A map's name is its file name, in capitals, keeping only what the menu
// font can draw: so renaming the file renames the map.
static string mapName(const filesystem::path &path) {
  string name;
  for (char c : path.stem().string()) {
    c = toupper((unsigned char)c);
    name += isalnum((unsigned char)c) || c == '-' || c == '.' ? c : ' ';
  }
  return name.substr(0, 24);
}
vector<SavedWorld> savedMaps(const filesystem::path &root,
                             const filesystem::path &bundled) {
  vector<SavedWorld> maps;
  error_code ec;
  for (auto &entry : filesystem::directory_iterator(root, ec)) {
    auto path = entry.path();
    if (path.extension() != ".ashmap" || !entry.is_regular_file(ec))
      continue;
    if (auto seed = storedSeed(path))
      maps.push_back({mapName(path), path.string(), *seed});
  }
  sort(maps.begin(), maps.end(),
       [](auto &a, auto &b) { return a.name < b.name; });
  if (!bundled.empty()) {
    auto included = savedMaps(bundled);
    for (auto &entry : included)
      entry.bundled = true;
    // The project directory also contains the source copy of each map.
    erase_if(maps, [&](const SavedWorld &local) {
      return ranges::any_of(included, [&](const SavedWorld &entry) {
        return filesystem::path(local.file).filename() ==
                   filesystem::path(entry.file).filename() &&
               local.seed == entry.seed;
      });
    });
    maps.insert(maps.begin(), included.begin(), included.end());
  }
  return maps;
}
string nextMapFile(const filesystem::path &root) {
  filesystem::create_directories(root);
  for (int i = 1;; i++) {
    ostringstream num;
    num << setfill('0') << setw(5) << i;
    auto path = root / ("map-" + num.str() + ".ashmap");
    if (!filesystem::exists(path))
      return path.string();
  }
}
string worldFromMap(const string &map, const filesystem::path &root) {
  auto seed = storedSeed(map);
  if (!seed)
    throw runtime_error("Not a map file");
  auto world = nextWorld(root, *seed);
  filesystem::copy_file(map, world.file);
  return world.file;
}
SavedWorld nextWorld(const filesystem::path &root, int seed) {
  filesystem::create_directories(root);
  for (int i = 1;; i++) {
    ostringstream num;
    num << setfill('0') << setw(5) << i;
    auto path = root / ("world-" + num.str() + ".db");
    if (!filesystem::exists(path))
      return {"WORLD " + num.str(), path.string(), seed};
  }
}
