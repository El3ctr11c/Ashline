// ===========================================================================
//  client.cpp  —  main(): window, title screen and the game loop
// ===========================================================================
//  The game loop uses a *fixed timestep*: the simulation always advances in
//  steps of exactly 1/60 s, however fast or slow frames are drawn. Each
//  frame adds the real elapsed time to an accumulator and runs as many
//  ticks as fit. Same ticks in, same world out, which is what lets the
//  server and every client agree on what happened.
#include "client.hpp"
#include "effects.hpp"
#include "music.hpp"
#include "render.hpp"
#include <SDL3/SDL_opengl.h>
#include <fstream>
#include <iostream>
using namespace std;

constexpr int TicksPerSecond = 60;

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
    window = SDL_CreateWindow("ASHLINE  /  ESC save and quit", 1280, 720,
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

// The title screen: a slowly panning view of the default world behind a
// list of worlds. Returns the chosen world, or "" to quit.
static string titleScreen(Platform &platform, Music &music, Effects &effects) {
  Game backdrop;
  auto &observer = backdrop.people["view"];
  observer.x = 19;
  observer.z = -6;
  observer.y = 21;
  observer.in.pitch = -.24;
  const array<const char *, 7> choices{"solo.db", "--relay",    "--river",
                                       "--lab",   "--workshop", "--front",
                                       "--atlas"};
  int cursor = 0;
  while (true) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT ||
          (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE))
        return "";
      if (e.type != SDL_EVENT_KEY_DOWN)
        continue;
      auto k = e.key.key;
      if (k == SDLK_F3)
        toggleReducedWeather();
      if (k == SDLK_UP || k == SDLK_DOWN) {
        int n = choices.size();
        cursor = (cursor + (k == SDLK_UP ? n - 1 : 1)) % n;
        effects.cue(Cue::Click);
      }
      if (k == SDLK_RETURN)
        return choices[cursor];
    }
    int width, height;
    SDL_GetWindowSizeInPixels(platform.window, &width, &height);
    backdrop.clock = (SDL_GetTicks() * 60 / 1000 + 4600) % dayTicks;
    observer.in.yaw = .13 + .13 * sin(backdrop.clock * .0007);
    music.update();
    effects.update(backdrop, "view");
    if (width > 0 && height > 0)
      draw(backdrop, "view", width, height, false, cursor, Tool::None, true,
           nullptr);
    SDL_GL_SwapWindow(platform.window);
    SDL_Delay(8);
  }
}

// Boarding or leaving an airship changes what "forward" means for the
// camera, so reset the look direction when that happens.
static void followHelmChanges(ClientState &c, const Player &player,
                              const Game &g, const Launch &launch) {
  if (player.helm == c.lastHelm)
    return;
  if (player.helm >= 0) {
    c.in.yaw = launch.scene == "chase" ? .67 : 0; // look relative to the hull
    c.in.pitch = -.26;
    c.help = false;
  } else if (c.lastHelm >= 0)
    c.in.yaw += g.w.ships[c.lastHelm].yaw; // back to world-relative
  c.lastHelm = player.helm;
}

// One step of the local (offline) simulation.
static void simulateTick(Game &g, Player &player, Store &db) {
  player.step(g.w, g.people);
  g.clock = (g.clock + 1) % dayTicks;
  g.w.advance(g.clock);
  g.w.grow(g.clock);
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

int main(int argc, char **argv) try {
  Platform platform;
  Music music;
  Effects effects;

  Launch launch = parseLaunch(argc, argv);
  if (launch.choice.empty() || launch.choice == "--menu") {
    launch.choice = titleScreen(platform, music, effects);
    if (launch.choice.empty())
      return 0; // quit from the title screen
  }
  SDL_SetWindowRelativeMouseMode(platform.window, true); // hide and capture

  // --- Start the session ----------------------------------------------------
  Game g;
  unique_ptr<Store> db; // local save; stays empty when playing online
  RemoteSession remote;
  Scenario scenario = describeScenario(launch); // before any file is opened
  ClientState c = initialClientState(launch, scenario);
  if (launch.online)
    connectToServer(remote, launch);
  else {
    startLocalGame(g, db, launch, scenario, c.id);
    c.in = g.people[c.id].in;
  }
  g.w.time = g.clock;
  g.w.chase = launch.scene == "chase";

  // --- Game loop: one iteration per drawn frame -----------------------------
  double previous = SDL_GetTicks() / 1000., accumulator = 0;
  int frames = 0;
  while (c.running) {
    music.update();
    SDL_Event e;
    while (SDL_PollEvent(&e))
      handleEvent(e, c, g, music, effects, db.get());
    if (launch.online) {
      receiveFromServer(remote, g, c);
      if (!c.ready) { // still joining
        SDL_Delay(5);
        continue;
      }
    }
    auto &player = g.people.at(c.id);
    followHelmChanges(c, player, g, launch);
    if (player.helm >= 0)
      c.tool = Tool::None; // hands are on the controls
    sampleHeldKeys(c, player);
    auto buttons = SDL_GetMouseState(nullptr, nullptr);

    // Run as many fixed ticks as the elapsed time covers. Capping the step
    // at 0.15 s stops a long pause (e.g. dragging the window) from causing
    // a burst of catch-up ticks.
    double now = SDL_GetTicks() / 1000.;
    accumulator += min(.15, now - previous);
    previous = now;
    while (accumulator >= 1. / TicksPerSecond) {
      accumulator -= 1. / TicksPerSecond;
      prepareTickAction(c, buttons);
      player.in = c.in;
      if (launch.online)
        sendInput(remote, c.in);
      else
        simulateTick(g, player, *db);
      c.in.action = Action::None; // each action is sent once
    }
    player.in = c.in; // look direction for drawing, even between ticks

    int width, height;
    SDL_GetWindowSizeInPixels(platform.window, &width, &height);
    if (width < 1 || height < 1) { // minimised
      SDL_Delay(20);
      continue;
    }
    effects.update(g, c.id);
    draw(g, c.id, width, height, c.help, c.menu, c.tool,
         launch.scene == "title", nullptr);
    if (launch.capture && ++frames == 32) {
      saveScreenshot(width, height);
      c.running = false;
    }
    SDL_GL_SwapWindow(platform.window);
    SDL_Delay(1);
  }
  if (db)
    db->save(g);
  else
    remote.link.closeLink();
  return 0;
} catch (exception &e) {
  cerr << e.what() << endl;
  return 1;
}
