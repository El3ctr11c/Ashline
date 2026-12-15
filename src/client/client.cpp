// ===========================================================================
//  client.cpp  —  main(): window, title screen and the game loop
// ===========================================================================
//  The game loop uses a *fixed timestep*: the simulation always advances in
//  steps of exactly 1/60 s, however fast or slow frames are drawn. Each
//  frame adds the real elapsed time to an accumulator and runs as many
//  ticks as fit. Same ticks in, same world out, which is what lets the
//  server and every client agree on what happened.
//
//  Monitors often refresh faster than 60 Hz (144, 165, 180 Hz...). Drawing
//  the latest tick on every frame would then show each position for two or
//  three frames before jumping: the motion looks like it stutters. So when
//  drawing we *interpolate*: show moving things part-way between the
//  previous tick and the latest one, by how far time has run into the next
//  tick. (Gaffer On Games, "Fix Your Timestep!", explains this well.)
#include "client/client.hpp"
#include "audio/effects.hpp"
#include "audio/music.hpp"
#include "client/menu.hpp"
#include "client/profile.hpp"
#include "render/render.hpp"
#include "sim/airship.hpp"
#include "sim/tank.hpp"
#include <SDL3/SDL_opengl.h>
#include <cmath>
#include <fstream>
#include <iostream>
using namespace std;

// Owns the SDL window and OpenGL context. The destructor cleans up on every
// way out of main(), including exceptions; C++ calls this pattern RAII
// ("resource acquisition is initialisation"). It replaces Java's
// try/finally: whatever is created in a constructor is released in the
// matching destructor when the object goes out of scope.
struct Platform {
  SDL_Window *window = nullptr;
  SDL_GLContext context = nullptr;
  Platform() {
    if (!SDL_Init(SDL_INIT_VIDEO))
      throw runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    window = SDL_CreateWindow("ASHLINE", 1280, 720,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!window)
      throw runtime_error(SDL_GetError());
    context = SDL_GL_CreateContext(window);
    if (!context)
      throw runtime_error(SDL_GetError());
    SDL_SetWindowMinimumSize(window, 640, 360);
    SDL_GL_SetSwapInterval(1); // wait for the display's refresh (vsync)
  }
  ~Platform() {
    if (context)
      SDL_GL_DestroyContext(context);
    if (window)
      SDL_DestroyWindow(window);
    SDL_Quit();
  }
  // A Platform can't be copied: two copies would destroy one window twice.
  Platform(const Platform &) = delete;
  Platform &operator=(const Platform &) = delete;
};

// --- Menus -------------------------------------------------------------------

// Applies the player's settings to the window, audio and renderer.
static void applyOptions(const Options &o, Platform &platform, Music &music,
                         Effects &effects) {
  music.gain(o.music / 100.f);
  effects.gain(o.effects / 100.f);
  setWeather(o.low);
  setPixelSize(o.pixels);
  bool fullscreen = SDL_GetWindowFlags(platform.window) & SDL_WINDOW_FULLSCREEN;
  if (fullscreen != o.fullscreen)
    SDL_SetWindowFullscreen(platform.window, o.fullscreen);
}

// Passes one event to the menu. Plays a click when the highlight moves, and
// applies and saves any setting that changed.
static void menuEvent(Frontend &menu, SDL_Event &e, Platform &platform,
                      Music &music, Effects &effects) {
  Options before = menu.options;
  int row = menu.row;
  auto page = menu.page;
  menu.event(e, platform.window);
  if (menu.row != row || menu.page != page)
    effects.cue(Cue::Click);
  if (menu.options != before) {
    menu.options.save();
    applyOptions(menu.options, platform, music, effects);
  }
}

// What the player picked on the title menu.
struct TitleChoice {
  std::string file;      // save file or preset flag, e.g. "solo.db", "--relay"
  int seed = 73;         // seed for a world that doesn't exist yet
  bool creative = false; // a new world from NEW WORLD, started in creative
};

// The title menu, drawn over a slowly panning view of the default world.
// Returns what to play, or nothing to quit.
static optional<TitleChoice> titleMenu(Platform &platform, Music &music,
                                       Effects &effects, Frontend &menu) {
  SDL_SetWindowRelativeMouseMode(platform.window, false); // show the cursor
  string message = menu.message; // e.g. why the last game ended
  menu.playing = false;
  menu.open(Frontend::Home);
  menu.message = message;
  Game backdrop;
  auto &observer = backdrop.people["view"];
  observer.x = 19;
  observer.z = -6;
  observer.y = 21;
  observer.in.pitch = -.24;
  while (true) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT)
        return nullopt;
      menuEvent(menu, e, platform, music, effects);
    }
    if (menu.quit)
      return nullopt;
    if (!menu.choice.empty()) {
      TitleChoice pick{menu.choice};
      if (menu.creating) {
        pick.seed = *parseSeed(menu.seed); // checked by the menu
        pick.creative = menu.creative;
      }
      menu.choice.clear();
      menu.creating = false;
      return pick;
    }
    int width, height;
    SDL_GetWindowSizeInPixels(platform.window, &width, &height);
    backdrop.clock = (SDL_GetTicks() * 60 / 1000 + 4600) % dayTicks;
    observer.in.yaw = .13 + .13 * sin(backdrop.clock * .0007);
    music.update();
    effects.update(backdrop, "view");
    if (width > 0 && height > 0)
      draw(backdrop, "view", width, height, ViewOptions{.titleView = true},
           &menu);
    SDL_GL_SwapWindow(platform.window);
    SDL_Delay(8);
  }
}

// Aboard an airship the look direction is relative to the ship (so it
// turns with the ship), so convert it when boarding or leaving. Taking a
// station turns you to face its controls, and a cannon can only aim
// within its arc.
static void followShipChanges(ClientState &c, const Player &player,
                              const Game &g) {
  if (player.aboard != c.lastAboard) {
    if (c.lastAboard >= 0)
      c.in.yaw += g.w.ships[c.lastAboard].yaw; // back to world-relative
    if (player.aboard >= 0) {
      c.in.yaw -= g.w.ships[player.aboard].yaw;
      c.help = false;
    }
    c.in.yaw = remainder(c.in.yaw, 2 * M_PI);
    c.lastAboard = player.aboard;
    c.lastStation = -1;
  }
  if (player.aboard >= 0 && player.station != c.lastStation) {
    if (player.station >= 0) {
      c.in.yaw = Deck::posts[player.station].facing;
      c.in.pitch = player.station == Deck::Helm ? -.22 : -.08;
    }
    c.lastStation = player.station;
  }
  if (player.gunning())
    Deck::aimCannon(player.station, c.in.yaw, c.in.pitch);
  // A tank works the same way: inside, the look turns with the hull.
  auto tank = g.w.tanks.find(player.driving);
  bool inTank = player.inTank && tank != g.w.tanks.end();
  if (inTank != c.lastInTank) {
    if (c.lastInTank)
      c.in.yaw += c.tankYaw; // back to world-relative
    else
      c.in.yaw -= tank->second.yaw, c.in.pitch = 0, c.help = false;
    c.in.yaw = remainder(c.in.yaw, 2 * M_PI);
    c.lastInTank = inTank;
  }
  if (inTank) {
    c.in.pitch = clamp(c.in.pitch, Armor::GunLow, Armor::GunHigh);
    c.tankYaw = tank->second.yaw;
  }
}

// --- Interpolation ----------------------------------------------------------
// Positions of the things the camera follows (players and airships). Other
// moving things (animals, projectiles) are not blended: they are small, and
// a slight step in them is hard to notice.
struct Motion {
  std::map<string, array<double, 3>> people;
  array<Airship, 2> ships{};
};
static Motion recordMotion(const Game &g) {
  Motion m;
  for (auto &[name, p] : g.people)
    m.people[name] = {p.x, p.y, p.z};
  m.ships = g.w.ships;
  return m;
}
// Put positions blended `t` of the way from `before` to `after` (0 <= t < 1)
// into the game. A jump of several blocks in one tick is a teleport (respawn,
// boarding): it is shown at once, not slid across.
static void blendMotion(Game &g, const Motion &before, const Motion &after,
                        double t) {
  auto mix = [&](double a, double b) {
    return abs(b - a) > 4 ? b : a + (b - a) * t;
  };
  for (auto &[name, p] : g.people) {
    auto old = before.people.find(name), now = after.people.find(name);
    if (old == before.people.end() || now == after.people.end())
      continue; // joined this tick
    p.x = mix(old->second[0], now->second[0]);
    p.y = mix(old->second[1], now->second[1]);
    p.z = mix(old->second[2], now->second[2]);
  }
  for (size_t i = 0; i < g.w.ships.size(); i++) {
    auto &a = before.ships[i], &b = after.ships[i];
    auto &s = g.w.ships[i];
    s.x = mix(a.x, b.x);
    s.y = mix(a.y, b.y);
    s.z = mix(a.z, b.z);
    // Blend angles the short way round: from 350 to 10 degrees is +20.
    double turn = remainder(b.yaw - a.yaw, 2 * M_PI);
    s.yaw = b.yaw - turn * (1 - t);
  }
  // People aboard ride the blended ship, so the deck never slides under them.
  for (auto &[name, p] : g.people)
    if (p.aboard >= 0 && g.w.ships[p.aboard].built &&
        before.people.contains(name))
      p.placeAboard(g.w);
}
static void restoreMotion(Game &g, const Motion &m) {
  for (auto &[name, pos] : m.people)
    if (auto it = g.people.find(name); it != g.people.end())
      tie(it->second.x, it->second.y, it->second.z) =
          tuple(pos[0], pos[1], pos[2]);
  g.w.ships = m.ships;
}

static double secondsNow() { return SDL_GetTicksNS() / 1e9; }

// One step of the local (offline) simulation.
static void simulateTick(Game &g, Player &player, Store &db) {
  player.step(g.w, g.people);
  g.carryCrew();
  g.clock = (g.clock + 1) % dayTicks;
  g.w.advance(g.clock);
  player.updateWalkers(g.w);
  g.watchPlayers();
  g.w.grow(g.clock);
  g.w.flowWater(g.clock);
  g.w.runFactory(g.clock);
  if (g.clock % (5 * TicksPerSecond) == 0)
    db.save(g); // autosave every 5 seconds
}

// Capture mode: write the frame as a binary PPM (the simplest image format:
// a short text header, then raw RGB bytes, top row first).
static void saveScreenshot(int width, int height) {
  vector<char> rgb(width * height * 3);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
  if (glGetError())
    throw runtime_error("OpenGL smoke test failed");
  ofstream out("frame.ppm", ios::binary);
  out << "P6\n" << width << " " << height << "\n255\n";
  for (int i = height - 1; i >= 0; i--) // OpenGL rows start at the bottom
    out.write(rgb.data() + 3 * i * width, width * 3);
}

// --- A game session
// --------------------------------------------------------------

enum class SessionEnd { ToTitle, QuitGame };

// Plays one world (or server) until the player quits. The world is saved
// on the way out, whichever way that is.
static SessionEnd playSession(const Launch &launch, bool startCreative,
                              Platform &platform, Music &music,
                              Effects &effects, Frontend &menu) {
  SDL_SetWindowRelativeMouseMode(platform.window, true); // hide and capture

  Game g;
  unique_ptr<Store> db; // local save; stays empty when playing online
  RemoteSession remote;
  Scenario scenario = describeScenario(launch); // before any file is opened
  ClientState c = initialClientState(launch, scenario);
  c.saveBar = !launch.capture;
  if (launch.online)
    connectToServer(remote, launch);
  else {
    startLocalGame(g, db, launch, scenario, c.id);
    if (startCreative)
      g.people[c.id].creative = true;
    auto &me = g.people[c.id];
    c.in = me.in;
    c.lastAboard = me.aboard; // a capture scene may start aboard
    c.lastStation = me.station;
    c.lastInTank =
        me.inTank && g.w.tanks.contains(me.driving); // ...or in a tank
    if (c.lastInTank)
      c.tankYaw = g.w.tanks.at(me.driving).yaw;
    c.syncBar(me.creative);
  }
  double lastHealth = -1, nextDamageSound = 0;
  int lastDeaths = 0;
  g.w.time = g.clock;
  g.w.chase = launch.scene == "chase" || launch.scene == "tank-sight";

  // The pause menu. Offline the world stops while it is open; online the
  // server keeps going, so we keep sending (empty) input.
  bool paused = false;
  // Captures can show a menu page over the game (ASHLINE_MENU = a
  // Frontend::Page number), to check how menus look.
  if (const char *page = getenv("ASHLINE_MENU"); page && launch.capture) {
    paused = menu.playing = menu.solo = true;
    menu.open(Frontend::Page(atoi(page)));
  }
  SessionEnd end = SessionEnd::QuitGame;

  // --- Game loop: one iteration per drawn frame -----------------------------
  double previous = secondsNow(), accumulator = 0;
  Motion beforeLastTick = recordMotion(g);
  int frames = 0;
  while (c.running) {
    PROFILE("FRAME");
    music.update();
    c.mouseSpeed = menu.options.sensitivity / 100.;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F3 &&
          !e.key.repeat && !paused) { // quick toggle for reduced weather
        menu.options.low = !menu.options.low;
        menu.options.save();
        applyOptions(menu.options, platform, music, effects);
      } else if (paused) {
        if (e.type == SDL_EVENT_QUIT)
          c.running = false;
        menuEvent(menu, e, platform, music, effects);
      } else {
        bool inventoryOpen = c.menu != 0;
        handleEvent(e, c, g, music, effects, db.get());
        if (inventoryOpen != (c.menu != 0))
          SDL_SetWindowRelativeMouseMode(platform.window, !c.menu);
      }
    }
    if (c.pauseRequested && !launch.capture) {
      c.pauseRequested = false;
      paused = true;
      menu.playing = true;
      menu.solo = !launch.online;
      menu.night = g.w.isNight(g.clock);
      menu.activeSeed = g.w.seed;
      menu.open(Frontend::Paused);
      SDL_SetWindowRelativeMouseMode(platform.window, false);
    }
    if (paused && menu.closed) { // resume
      if (menu.toggleDaylight && !launch.online)
        g.w.toggleDaylight(g.clock);
      menu.toggleDaylight = false;
      paused = false;
      menu.closed = false;
      SDL_SetWindowRelativeMouseMode(platform.window, true);
    }
    if (menu.exportMap) { // pause menu: save this world as a custom map
      menu.exportMap = false;
      if (db) {
        auto &me = g.people.at(c.id);
        try {
          db->save(g);
          string file = nextMapFile("maps");
          db->exportMap(file, {me.x, me.y, me.z});
          string name = filesystem::path(file).filename().string();
          for (auto &ch : name)
            ch = toupper((unsigned char)ch);
          menu.message = "SAVED MAPS/" + name;
        } catch (const exception &) {
          menu.message = "COULD NOT SAVE THE MAP";
        }
      }
    }
    if (menu.toTitle || menu.quit) {
      end = menu.toTitle ? SessionEnd::ToTitle : SessionEnd::QuitGame;
      menu.toTitle = menu.quit = false;
      break;
    }
    if (launch.online) {
      receiveFromServer(remote, g, c);
      if (!c.ready) { // still joining
        SDL_Delay(5);
        continue;
      }
    }
    auto &player = g.people.at(c.id);
    if (c.speedStep) { // - or + in creative: the same setting as the menu's
      menu.options.creativeSpeed =
          Input::stepSpeed(menu.options.creativeSpeed, c.speedStep);
      menu.options.save();
      c.speedStep = 0;
      c.speedShown = SDL_GetTicks();
    }
    c.in.creativeSpeed = menu.options.creativeSpeed;
    c.in.avatar = c.avatar;
    c.syncBar(player.creative);
    followShipChanges(c, player, g);
    if (player.aboard < 0 && c.tool != toolFor(c.bar.selected()))
      c.selectSlot(c.bar.active);
    if (player.aboard >= 0 || player.inTank)
      c.tool = Tool::None; // aboard, hands are for the ship (or the tank)
    SDL_MouseButtonFlags buttons = 0;
    if (paused) {
      c.in.keys = 0; // the menu has the keyboard and mouse
      c.in.action = Action::None;
    } else {
      sampleHeldKeys(c, player);
      buttons = SDL_GetMouseState(nullptr, nullptr);
    }

    // Run as many fixed ticks as the elapsed time covers. Capping the step
    // at 0.15 s stops a long pause (e.g. dragging the window) from causing
    // a burst of catch-up ticks.
    double now = secondsNow();
    if (!paused || launch.online)
      accumulator += min(.15, now - previous);
    previous = now;
    while (accumulator >= 1. / TicksPerSecond) {
      accumulator -= 1. / TicksPerSecond;
      PROFILE("simulation tick");
      prepareTickAction(c, buttons, player.operatingTurret());
      player.in = c.in;
      if (player.in.action == Action::Craft)
        player.in.slot = c.craftId;
      if (launch.online)
        sendInput(remote, player.in);
      else {
        beforeLastTick = recordMotion(g);
        simulateTick(g, player, *db);
      }
      c.in.action = Action::None; // each action is sent once
    }
    c.syncBar(player.creative);
    player.in = c.in; // look direction for drawing, even between ticks
    if (c.atBench && (player.creative || !player.facingBench(g.w))) {
      c.atBench = false;
      c.menu = 0;
      c.drag = {};
      c.waitRelease = true;
      SDL_SetWindowRelativeMouseMode(platform.window, true);
    }

    int width, height;
    SDL_GetWindowSizeInPixels(platform.window, &width, &height);
    if (width < 1 || height < 1) { // minimised
      SDL_Delay(20);
      continue;
    }
    {
      PROFILE("audio update");
      // Throttle continuous damage from hunger and wire, and ignore the
      // initial health value when joining a world.
      if (lastHealth >= 0 &&
          (player.health < lastHealth || player.deaths > lastDeaths) &&
          (now >= nextDamageSound || lastHealth - player.health >= 1)) {
        effects.cue(Cue::RobotDamage);
        nextDamageSound = now + .65;
      }
      lastHealth = player.health;
      lastDeaths = player.deaths;
      effects.update(g, c.id);
    }
    {
      PROFILE("draw()");
      // Online, the server decides positions, so there is nothing to blend.
      bool blend = !launch.online;
      Motion latest = recordMotion(g);
      if (blend)
        blendMotion(g, beforeLastTick, latest,
                    accumulator * TicksPerSecond); // fraction of a tick
      ViewOptions view{c.help,      c.minimap,  c.camera,
                       c.menu,      c.tool,     c.bar,
                       c.drag,      c.atBench,  launch.scene == "title",
                       c.robotPage, c.robotRow, c.avatar};
      // Show the creative speed for 1.5 s after it changes.
      if (c.speedShown && SDL_GetTicks() - c.speedShown < 1500)
        view.speedShown = menu.options.creativeSpeed;
      draw(g, c.id, width, height, view, paused ? &menu : nullptr);
      if (blend)
        restoreMotion(g, latest); // the simulation continues from here
    }
    if (launch.capture && ++frames == 32) {
      saveScreenshot(width, height);
      c.running = false;
    }
    {
      PROFILE("swap (GPU + vsync)");
      SDL_GL_SwapWindow(platform.window);
    }
    SDL_Delay(1);
    Profiler::get().frameDone();
  }
  if (db)
    db->save(g);
  else
    remote.link.closeLink();
  return end;
}

// Messages from errors are shown in the menu's font, which has capitals only.
static string forMenu(string text) {
  for (char &ch : text)
    ch = toupper(ch);
  return text.size() > 40 ? text.substr(0, 37) + "..." : text;
}

int main(int argc, char **argv) try {
  Platform platform;
  Music music;
  Effects effects;
  Frontend menu;
  menu.options.load();
  applyOptions(menu.options, platform, music, effects);

  Launch launch = parseLaunch(argc, argv);
  bool showTitle = launch.choice.empty() || launch.choice == "--menu";
  bool startCreative = false;
  while (true) {
    if (showTitle) {
      auto pick = titleMenu(platform, music, effects, menu);
      if (!pick)
        return 0; // quit from the title menu
      launch = Launch{};
      launch.choice = pick->file;
      launch.seed = pick->seed;
      startCreative = pick->creative;
    }
    SessionEnd end;
    try {
      end = playSession(launch, startCreative, platform, music, effects, menu);
    } catch (const exception &e) {
      if (!showTitle)
        throw; // started from the command line: report it and stop
      menu.message = forMenu(e.what()); // e.g. a lost server connection
      continue;
    }
    if (end == SessionEnd::QuitGame || launch.capture)
      return 0;
    showTitle = true;
  }
} catch (exception &e) {
  cerr << e.what() << endl;
  return 1;
}
