#pragma once
#include "sim/game.hpp"
#include <filesystem>
#include <optional>
struct SavedWorld {
  std::string name, file;
  int seed;
  bool bundled = false;
};
int rollSeed();
std::optional<int> parseSeed(std::string_view s);
std::vector<SavedWorld> savedWorlds(const std::filesystem::path &root);
// Deletes a saved world's file, and the side files SQLite may keep next
// to it. Returns false if the world file could not be removed.
bool deleteWorld(const std::string &file);
SavedWorld nextWorld(const std::filesystem::path &root, int seed);

// Custom maps: worlds shared as single .ashmap files (Store::exportMap)
// in a maps/ folder. Each is listed with its file name as its name.
std::vector<SavedWorld> savedMaps(const std::filesystem::path &root,
                                  const std::filesystem::path &bundled = {});
// A free file name for a new map, maps/map-00001.ashmap and so on.
std::string nextMapFile(const std::filesystem::path &root);
// Starts a new world from a map: copies it into `root` as the next
// world-NNNNN.db and returns that file. The map itself is left alone.
std::string worldFromMap(const std::string &map,
                         const std::filesystem::path &root);
