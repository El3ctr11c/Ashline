#pragma once
// ===========================================================================
//  avatar.hpp  —  how a player's robot looks
// ===========================================================================
//  Every player is a robot sent to colonise this world, and later to fight
//  the other players' robots. Each robot is put together from six choices:
//  three colours (plating, trim, glow) and three parts (head, frame, back).
//
//  The choices travel with every tick's Input, so other players see your
//  robot. To keep that cheap they are packed into one number, 4 bits per
//  choice: choice i is (code >> 4 * i) & 15. All zeros is the default
//  robot, so an older client or save that sends nothing gets that.
#include <array>

struct Avatar {
  enum Choice { Plating, Trim, Glow, Head, Frame, Back, Choices };
  std::array<int, Choices> pick{}; // index into each choice's options

  // How many options each choice has.
  static constexpr std::array<int, Choices> options{8, 8, 6, 4, 3, 4};

  unsigned pack() const {
    unsigned code = 0;
    for (int i = 0; i < Choices; i++)
      code |= unsigned(pick[i]) << (4 * i);
    return code;
  }
  // Out-of-range parts (say, from a newer or tampered client) fall back to
  // the first option instead of reading past the end of a table.
  static Avatar unpack(unsigned code) {
    Avatar a;
    for (int i = 0; i < Choices; i++) {
      int v = (code >> (4 * i)) & 15;
      a.pick[i] = v < options[i] ? v : 0;
    }
    return a;
  }
  int plating() const { return platingColors[pick[Plating]]; }
  int trim() const { return trimColors[pick[Trim]]; }
  int glow() const { return glowColors[pick[Glow]]; }

  // --- The options -------------------------------------------------------
  static constexpr int platingColors[] = {0x59626b, 0x8e2b2b, 0x2d4a86,
                                          0xc9c0aa, 0x56653a, 0x87492a,
                                          0x26282c, 0xdadfe3};
  static constexpr const char *platingNames[] = {
      "GUNMETAL", "CRIMSON", "COBALT", "BONE",
      "OLIVE",    "RUST",    "BLACK",  "WHITE"};
  static constexpr int trimColors[] = {0x1d1f23, 0xa9823f, 0x9c5636, 0xb7c0c7,
                                       0x3b4148, 0xd8a31f, 0x6b2f6b, 0x2f6b5d};
  static constexpr const char *trimNames[] = {
      "CARBON", "BRASS", "COPPER", "CHROME", "STEEL", "HAZARD", "PLUM", "TEAL"};
  static constexpr int glowColors[] = {0xffb03a, 0xff3b2f, 0x45e3ff,
                                       0x6dff66, 0xc56bff, 0xf2f6ff};
  static constexpr const char *glowNames[] = {"AMBER", "RED",    "CYAN",
                                              "GREEN", "VIOLET", "WHITE"};
  static constexpr const char *headNames[] = {"VISOR", "TWIN OPTICS", "CYCLOPS",
                                              "GRILLE"};
  static constexpr const char *frameNames[] = {"STANDARD", "SCOUT", "BRUTE"};
  static constexpr const char *backNames[] = {"EXHAUST", "ANTENNA", "FINS",
                                              "NONE"};
  static constexpr const char *choiceNames[] = {"PLATING", "TRIM",  "GLOW",
                                                "HEAD",    "FRAME", "BACK"};
  const char *optionName(int choice) const {
    int v = pick[choice];
    switch (choice) {
    case Plating:
      return platingNames[v];
    case Trim:
      return trimNames[v];
    case Glow:
      return glowNames[v];
    case Head:
      return headNames[v];
    case Frame:
      return frameNames[v];
    default:
      return backNames[v];
    }
  }
};
