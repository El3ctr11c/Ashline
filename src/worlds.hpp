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
SavedWorld nextWorld(const std::filesystem::path &root, int seed);
