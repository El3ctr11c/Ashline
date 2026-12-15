#pragma once
// ===========================================================================
//  client.hpp  —  state shared by the graphical client's source files
// ===========================================================================
//  Client files:
//    client.cpp     main(): window, title menu, pause menu, game loop
//    menu.cpp       the menu panels themselves (Frontend)
//    scenarios.cpp  which save to open and how preset/test worlds start
//    controls.cpp   keyboard and mouse -> Input for the simulation
//    remote.cpp     playing on a server: reading its messages
//  Drawing lives in the renderer files (see render.hpp).
#include "client/hotbar.hpp"
#include "sim/game.hpp"
#include <SDL3/SDL.h>
#include <memory>

class Effects;
class Music;

// How the game was started.
//   ashline                         title screen
//   ashline FILE.db [SEED]          open (or create) that save directly
//   ashline --relay | --river | --lab | --workshop | --front | --atlas
//                                   a preset world, created on first visit
//   ashline join HOST NAME [PORT]   play on a dedicated server
//   ashline capture FILE SEED SCENE render one scene, save frame.ppm, quit
struct Launch {
  std::string choice; // argv[1], or what the title screen picked
  bool online = false;
  bool capture = false;
  std::string scene; // capture scene name, e.g. "pit" or "helm"
  int seed = 73;
  std::string host, name; // online only
  int port = 4177;
};
Launch parseLaunch(int argc, char **argv);

// What the client loop keeps from one frame to the next.
struct ClientState {
  std::string id = "solo"; // our player's name in Game::people
  Input in;                // being built up for the next simulation tick
  Tool tool = Tool::None;
  Hotbar bar;
  InventoryDrag drag;
  bool atBench = false;
  int craftId = 0; // recipe requested for the upcoming tick
  int menu = 0;    // highlighted inventory item, or 0 when closed
  // The inventory's ROBOT tab: open instead of an item page, and which of
  // its rows is highlighted. `avatar` is our robot's look (Avatar::pack),
  // kept in ashline-avatar.cfg.
  bool robotPage = false;
  int robotRow = 0;
  unsigned avatar = 0;
  void loadAvatar();
  void saveAvatar() const;
  bool creativeBar = false, barReady = false, waitRelease = false;
  bool saveBar = true, pinned = false;
  void syncBar(bool creative);
  void selectSlot(int index);
  bool help = true;                            // show the controls panel
  bool minimap = true;                         // show the map in the corner
  CameraView camera = CameraView::FirstPerson; // F7
  bool running = true;                         // false ends the game loop
  bool pauseRequested = false; // Esc was pressed: open the pause menu
  double mouseSpeed = 1;       // mouse look sensitivity, from Settings
  bool ready = true;           // online: false until the first snapshot arrives
  int lastAboard = -1;         // airship we were on last frame (-1: none)
  int lastStation = -1;        // ...and the station we held there
  int speedStep = 0;           // - or + pressed: change creative speed
  unsigned long speedShown = 0; // when it last changed (ms), for the HUD
  bool lastInTank = false;      // in a tank last frame...
  double tankYaw = 0;           // ...and its heading then
};

// --- scenarios.cpp ----------------------------------------------------------
// What a launch asks for, worked out once before any save file is opened
// (presets build their world only on the first visit, i.e. when their save
// file does not exist yet).
struct Scenario {
  std::string file;  // save to open; ":memory:" for captures
  bool firstVisit;   // `file` did not exist before this launch
  bool tutorial;     // relay yard: start in wiring mode
  bool startLab;     // build the creative lab showcase
  bool startFactory; // build a workshop (also true for the lab)
};
Scenario describeScenario(const Launch &launch);

// The client state a session starts with (tool, open menus, help panel).
ClientState initialClientState(const Launch &launch, const Scenario &s);

// Opens the save and sets up a preset world or capture scene if needed.
void startLocalGame(Game &g, std::unique_ptr<Store> &db, const Launch &launch,
                    const Scenario &s, const std::string &id);

// --- controls.cpp -----------------------------------------------------------
// Reacts to one SDL event (key press, mouse click or movement).
void handleEvent(const SDL_Event &e, ClientState &c, Game &g, Music &music,
                 Effects &effects, Store *db);
// Reads keys that are held down (movement) into c.in.keys.
void sampleHeldKeys(ClientState &c, const Player &player);
// Fills in c.in.action for one tick from held mouse buttons and the tool.
void prepareTickAction(ClientState &c, SDL_MouseButtonFlags buttons,
                       bool mounted);

// --- remote.cpp -------------------------------------------------------------
struct RemoteSession {
  Link link;
  std::map<std::string, Player> pending; // players in the snapshot being read
};
void connectToServer(RemoteSession &r, const Launch &launch);
// Applies every complete message the server has sent so far.
void receiveFromServer(RemoteSession &r, Game &g, ClientState &c);
void sendInput(RemoteSession &r, const Input &in);
