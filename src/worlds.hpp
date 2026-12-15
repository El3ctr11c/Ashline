#pragma once
#include "game.hpp"
#include <filesystem>
#include <optional>
struct SavedWorld {
 string name,file;
 int seed;
};
int rollSeed();
optional<int> parseSeed(string_view s);
vector<SavedWorld> savedWorlds(const filesystem::path& root);
SavedWorld nextWorld(const filesystem::path& root,int seed);
