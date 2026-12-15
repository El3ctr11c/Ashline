#pragma once
#include "game.hpp"
#include <filesystem>
#include <optional>
struct SavedWorld {
  std::string name, file;
  int seed;
};
int rollSeed();
std::optional<int> parseSeed(std::string_view s);
std::vector<SavedWorld> savedWorlds(const std::filesystem::path &root);
// Deletes a saved world's file, and the side files SQLite may keep next
// to it. Returns false if the world file could not be removed.
bool deleteWorld(const std::string &file);
SavedWorld nextWorld(const std::filesystem::path &root, int seed);
