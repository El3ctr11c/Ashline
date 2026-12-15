#pragma once
#include "sim/player.hpp"
#include <algorithm>
#include <array>
#include <istream>
#include <ostream>

inline const char *itemName(int id) {
  static constexpr const char *names[] = {"",
                                          "WIRING",
                                          "FIELD KNIFE",
                                          "HUNTING RIFLE",
                                          "SPEAR",
                                          "PULSE",
                                          "NOVA",
                                          "BLAST ORB",
                                          "COMET ROCKET",
                                          "EMBER ROCKET",
                                          "BERRIES",
                                          "FLASK",
                                          "SEEDS",
                                          "RAW MEAT",
                                          "MEAL",
                                          "PUMP",
                                          "IRON SWORD",
                                          "STONE SWORD",
                                          "STONE PICKAXE",
                                          "IRON PICKAXE",
                                          "STONE HATCHET",
                                          "IRON HATCHET",
                                          "SPARK PISTOL",
                                          "STORM CARBINE",
                                          "AK-47"};
  static_assert(std::size(names) == int(Tool::AK47) + 1);
  return id < 0 ? names[-id] : blockNames[id];
}
inline int quantity(const Player &p, int id) {
  if (benchTool(id) && !p.creative)
    return p.hasTool(toolFor(id)) ? -1 : 0;
  if (isMachine(id) && !p.creative && p.bag[id])
    return p.bag[id];
  switch (toolFor(id)) {
  case Tool::Berries:
    return p.berries;
  case Tool::Flask:
    return p.flask;
  case Tool::Seeds:
    return p.seeds;
  case Tool::Meat:
    return p.meat;
  case Tool::Meal:
    return p.meals;
  default:
    return id > 0 && !isMachine(id) && !p.creative ? p.bag[id] : -1;
  }
}

struct ItemPage {
  const char *name;
  std::vector<int> items;
};
inline const std::vector<ItemPage> &catalog(bool creative) {
  static const std::vector<ItemPage> normal{
      {"TOOLS",
       {item(Tool::Knife), item(Tool::Spear), item(Tool::Rifle),
        item(Tool::Wiring), item(Tool::Sword), item(Tool::StoneSword)}},
      {"PACK",
       {Soil, Rock, Log, Plank, Brick, IronOre, Sand, Coal, Copper, Sticks,
        Ingot, Plate}},
      {"SUPPLIES",
       {item(Tool::Berries), item(Tool::Flask), item(Tool::Seeds),
        item(Tool::Meat), item(Tool::Meal), item(Tool::PumpPlan)}},
      {"BUILD",
       {Cobble, StoneBrick, Timber, Thatch, Plaster, Ramp, Slab, Door, Window,
        Redwood, Concrete, Asphalt}},
      {"CAMP",
       {Bench, Forge, Campfire, Crate, Pipe, Tank, MossStone, Sandbag,
        BarbedWire, TankTrap, CharredLog}},
      {"FACTORY",
       {Generator, Cable, Battery, Drill, Furnace, Belt, Press, Shipyard}},
      {"MINING",
       {item(Tool::StonePick), item(Tool::IronPick), item(Tool::StoneHatchet),
        item(Tool::IronHatchet), Torch, Scrap, Electronics, Hull, Grating,
        CanvasSkin, RedCanvas}},
      {"FRONT",
       {item(Tool::SparkPistol), item(Tool::StormCarbine), item(Tool::AK47),
        GunTurret}},
      {"POWER", {Solar, Wind, Switch, Logic, Sequencer, Lamp}}};
  static const auto expanded = [] {
    auto pages = normal;
    auto &tools = pages.front().items;
    for (auto t : {Tool::Pulse, Tool::Nova, Tool::BlastOrb, Tool::CometRocket,
                   Tool::EmberRocket})
      tools.push_back(item(t));
    pages[4].items.push_back(Water); // CAMP: a water source, placed free
    return pages;
  }();
  return creative ? expanded : normal;
}
inline int pageFor(int id, bool creative) {
  auto &pages = catalog(creative);
  for (int i = 0; i < int(pages.size()); ++i)
    if (std::ranges::count(pages[i].items, id))
      return i;
  return -1;
}

struct Hotbar {
  std::array<int, 10> slots{Soil,
                            Rock,
                            Log,
                            Plank,
                            Brick,
                            IronOre,
                            Sand,
                            item(Tool::Knife),
                            item(Tool::Spear),
                            item(Tool::Rifle)};
  int active = 0;
  int selected() const { return slots[active]; }
  int inventorySelection() const { return selected() ? selected() : Soil; }
  void assign(int index, int id) {
    if (!id) {
      slots[index] = 0;
      return;
    }
    auto old = std::ranges::find(slots, id);
    if (old == slots.end())
      slots[index] = id;
    else
      std::swap(*old, slots[index]);
  }
  bool read(std::istream &in, bool creative) {
    Hotbar next;
    for (auto &id : next.slots)
      if (!(in >> id) || (id && pageFor(id, creative) < 0))
        return false;
    for (int id : next.slots)
      if (id && std::ranges::count(next.slots, id) != 1)
        return false;
    *this = next;
    return true;
  }
  void write(std::ostream &out) const {
    for (int id : slots)
      out << id << ' ';
    out << '\n';
  }
};

// A drag is only a preview until the button is released over a destination.
struct InventoryDrag {
  int id = 0, source = -1; // -1 for the upper inventory grid
  int startX = 0, startY = 0, x = 0, y = 0;
  bool moving = false;
  int target = -1;
  bool overPack = false;
};

// Inventory hit testing uses the same logical pixels as the panel.
struct InventoryLayout {
  static constexpr int width = 840, height = 480, columns = 6;
  static constexpr int left = 24, tabs = 64, grid = 108, bar = 372;
  static constexpr int tabWidth = 79, cellWidth = 132, cellHeight = 88,
                       slotWidth = 79;
  static constexpr int craftX = 584, craftY = 291, craftW = 230, craftH = 40;
  // The ROBOT tab: a preview on the left, one row per choice on the right
  // (Avatar::Choices of them, then RANDOMIZE).
  static constexpr int robotX = 310, robotY = 112, robotW = 506, robotRowH = 30,
                       robotRows = Avatar::Choices + 1;
  float scale, x, y;
  InventoryLayout(int w, int h)
      : scale(std::min({1.f, w / 872.f, h / 512.f})),
        x((w - width * scale) / 2), y((h - height * scale) / 2) {}
};
