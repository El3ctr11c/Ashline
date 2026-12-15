#include "worlds.hpp"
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
    sqlite3 *db = nullptr;
    if (sqlite3_open_v2(path.string().c_str(), &db, SQLITE_OPEN_READONLY,
                        nullptr) == SQLITE_OK) {
      sqlite3_stmt *stmt = nullptr;
      if (sqlite3_prepare_v2(db, "SELECT seed FROM meta LIMIT 1", -1, &stmt,
                             nullptr) == SQLITE_OK &&
          sqlite3_step(stmt) == SQLITE_ROW)
        saves.push_back(
            {"WORLD " + number, path.string(), sqlite3_column_int(stmt, 0)});
      sqlite3_finalize(stmt);
    }
    sqlite3_close(db);
  }
  sort(saves.begin(), saves.end(),
       [](auto &a, auto &b) { return a.name > b.name; });
  return saves;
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
