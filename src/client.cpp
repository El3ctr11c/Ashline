#include "effects.hpp"
#include "flight.hpp"
#include "game.hpp"
#include "music.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <fstream>
#include <iostream>
#include <memory>
using namespace std;
// Defined in render.cpp. The new title menu (menu.cpp, Frontend) is not
// wired in yet, so the client always passes no menu panel.
struct Frontend;
void setWeather(bool low);
void draw(Game &, string, int, int, bool, int, Tool, bool, const Frontend *);
static void weatherOption() { // F3: toggle reduced rain/storm effects
  static bool low = false;
  setWeather(low = !low);
}
int main(int argc, char **argv) try {
  if (!SDL_Init(SDL_INIT_VIDEO))
    throw runtime_error(SDL_GetError());
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  auto win = SDL_CreateWindow("ASHLINE  /  ESC save and quit", 1280, 720,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
  if (!win)
    throw runtime_error(SDL_GetError());
  auto ctx = SDL_GL_CreateContext(win);
  if (!ctx)
    throw runtime_error(SDL_GetError());
  SDL_SetWindowMinimumSize(win, 640, 360);
  SDL_GL_SetSwapInterval(1);

  Music music;
  Effects effects;
  string choice = argc > 1 ? argv[1] : "";
  if (choice.empty() || choice == "--menu") {
    Game backdrop;
    auto &observer = backdrop.people["view"];
    observer.x = 19;
    observer.z = -6;
    observer.y = 21;
    observer.in.pitch = -.24;
    int cursor = 0;
    while (choice.empty() || choice == "--menu") {
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT ||
            (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE)) {
          effects.close();
          music.skip();
          SDL_GL_DestroyContext(ctx);
          SDL_DestroyWindow(win);
          SDL_Quit();
          return 0;
        }
        if (e.type == SDL_EVENT_KEY_DOWN) {
          auto k = e.key.key;
          if (k == SDLK_F3)
            weatherOption();
          if (k == SDLK_UP || k == SDLK_DOWN) {
            cursor = (cursor + (k == SDLK_UP ? 6 : 1)) % 7;
            effects.cue(Cue::Click);
          }
          if (k == SDLK_RETURN)
            choice = array{"solo.db",    "--relay", "--river", "--lab",
                           "--workshop", "--front", "--atlas"}[cursor];
        }
      }
      int width, height;
      SDL_GetWindowSizeInPixels(win, &width, &height);
      backdrop.clock = (SDL_GetTicks() * 60 / 1000 + 4600) % 72000;
      observer.in.yaw = .13 + .13 * sin(backdrop.clock * .0007);
      music.update();
      effects.update(backdrop, "view");
      if (width > 0 && height > 0)
        draw(backdrop, "view", width, height, false, cursor, Tool::None, true,
             nullptr);
      SDL_GL_SwapWindow(win);
      SDL_Delay(8);
    }
  }
  SDL_SetWindowRelativeMouseMode(win, true);

  Game g;
  Link link;
  unique_ptr<Store> db;
  bool online = argc > 1 && string(argv[1]) == "join",
       capture = argc > 1 && string(argv[1]) == "capture";
  bool atlas = choice == "--atlas";
  bool front = choice == "--front";
  bool yard = choice == "--relay";
  bool lab = choice == "--lab";
  bool demo = choice == "--workshop";
  string scene = capture && argc > 3 ? argv[3] : "";
  bool tutorial = yard || scene == "relay" || scene == "storm";
  bool startLab = (lab && !filesystem::exists("lab.db")) || scene == "lab" ||
                  scene == "power";
  bool startFactory = startLab ||
                      (demo && !filesystem::exists("workshop.db")) ||
                      scene == "factory" || scene == "inventory";
  string id = "solo";
  map<string, Player> pending;
  if (online) {
    if (argc < 4)
      throw runtime_error("join IPv4 NAME [PORT]");
    id = argv[3];
    link.fd = dial(argv[2], argc > 4 ? stoi(argv[4]) : 4177);
    link.output = id + "\n";
  } else {
    bool valley = choice == "--river" && !filesystem::exists("river.db");
    bool fresh = tutorial && (!yard || !filesystem::exists("relay.db"));
    bool newAtlas = atlas && !filesystem::exists("atlas.db");
    bool newFront = front && !filesystem::exists("front.db");
    db = make_unique<Store>(capture               ? ":memory:"
                            : atlas               ? "atlas.db"
                            : front               ? "front.db"
                            : choice == "--river" ? "river.db"
                            : yard                ? "relay.db"
                            : lab                 ? "lab.db"
                            : demo                ? "workshop.db"
                            : argc > 1            ? argv[1]
                                                  : "solo.db",
                            g, argc > 2 ? stoi(argv[2]) : 73);
    auto &p = g.people[id];
    p = db->load(id);
    if (p.helm >= 0)
      p.disembark(g.w);
    if (fresh) {
      g.w.relayYard();
      p.creative = true;
      p.x = .5;
      p.y = 20.65;
      p.z = 4.1;
      p.in.pitch = -.49;
      g.clock = scene == "storm" ? 9100 : 1200;
      db->save(g);
    }
    if (startFactory) {
      if (startLab)
        g.w.showcase();
      else
        g.w.workshop();
      p.z = 3.6;
      p.in.pitch = -.23;
      if (startLab) {
        p.creative = true;
        p.x = -1.5;
        p.y = 21.8;
        p.z = 5.6;
        p.in.yaw = -.14;
        p.in.pitch = -.34;
      }
      p.bag[Log] = 10;
      p.bag[Plank] = 24;
      p.bag[IronOre] = 14;
      p.bag[Rock] = 32;
      p.bag[Ingot] = 6;
      p.bag[Plate] = 2;
      for (int i = 1; i <= 14; i++)
        g.w.runFactory(i * 60);
      g.clock = 840;
      db->save(g);
    }
    if (capture && argc > 3 && string(argv[3]) == "pit") {
      // Fixed test excavation straddling x=0, using regular terrain edits.
      for (int x = -4; x <= 3; x++)
        for (int z = -8; z < 0; z++)
          for (int y = 14; y <= 19; y++)
            if (pow(x + .5, 2) + pow(z + 4.5, 2) + pow((y - 19) * .82, 2) < 10)
              g.w.put({x, y, z}, Air);
      p.z = 1.7;
      p.in.pitch = -.55;
    }
    if (valley || scene == "river" || scene == "rain" || scene == "title") {
      p.creative = true;
      p.x = 19;
      p.y = 21;
      p.z = -6;
      p.in.yaw = .38;
      p.in.pitch = -.29;
      g.clock = scene == "rain" ? 9100 : 2000;
    }
    if (scene == "title")
      p.in.yaw = .16;
    if (scene == "moon" || scene == "sky" || scene == "sunset") {
      p.creative = true;
      p.y = 25;
      p.in.pitch = scene == "sky" ? 1.52 : .39;
      g.clock = scene == "moon" ? 36000 : scene == "sky" ? 2400 : 16200;
      if (scene == "sunset")
        p.in.yaw = 1.4;
    }
    g.w.raids = front || scene == "airship";
    if (newFront || newAtlas || scene == "airship" || scene == "helm" ||
        scene == "chase") {
      p.creative = true;
      p.x = .5;
      p.z = (newFront || newAtlas) ? 5 : 20;
      p.y = (newFront || newAtlas) ? 25 : 32;
      p.in.pitch = (newFront || newAtlas) ? .55 : .16;
      g.clock = 2150;
      if (scene == "helm" || scene == "chase") {
        p.z = 5;
        p.in.action = Action::Helm;
        p.step(g.w, g.people);
        p.in.yaw = 0;
        p.in.pitch = -.25;
      }
    }
    if (scene == "snow" || scene == "desert" || scene == "mountains" ||
        scene == "meadow") {
      p.creative = true;
      p.x = scene == "desert" ? 134 : scene == "mountains" ? -164 : 0;
      p.z = scene == "snow"        ? -134
            : scene == "meadow"    ? 178
            : scene == "mountains" ? 42
                                   : 14;
      p.y = scene == "mountains" ? 45
            : scene == "desert"  ? 25
            : scene == "snow"    ? 36
                                 : 32;
      p.in.pitch = scene == "mountains" ? -.11 : -.27;
      g.clock = 3800;
    }
    if (scene == "stag") {
      p.creative = true;
      p.x = 9;
      p.z = -4;
      p.y = g.w.height(9, -4) + 1;
      p.in.yaw = 1.96;
      p.in.pitch = -.13;
      g.clock = 0;
    }
    while (p.blocked(g.w))
      p.y++;
  }
  g.w.time = g.clock;
  g.w.chase = scene == "chase";
  Tool tool = tutorial ? Tool::Wiring : Tool::None;
  int menu = scene == "power"       ? Sequencer
             : scene == "inventory" ? Generator
                                    : 0;
  Input in;
  if (!online)
    in = g.people[id].in;
  bool running = true,
       help = !tutorial && !startLab && !lab && !demo && !front && !capture &&
              scene != "factory",
       ready = !online;
  double prev = SDL_GetTicks() / 1000., acc = 0;
  int lastHelm = -1;
  int frames = 0;
  while (running) {
    music.update();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT)
        running = false;
      if (!menu && e.type == SDL_EVENT_MOUSE_MOTION) {
        in.yaw = remainder(in.yaw + e.motion.xrel * .0028, 6.283185);
        in.pitch = clamp(in.pitch - e.motion.yrel * .0028, -1.55, 1.55);
      }
      if (!menu && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        in.action = e.button.button == SDL_BUTTON_LEFT    ? Action::Primary
                    : e.button.button == SDL_BUTTON_RIGHT ? Action::Place
                                                          : Action::None;
      if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        auto k = e.key.key;
        if (!menu &&
            (k == SDLK_L || (k == SDLK_ESCAPE && tool == Tool::Wiring))) {
          tool = tool == Tool::Wiring ? Tool::None : Tool::Wiring;
          in.action = Action::WireCancel;
          continue;
        }
        if (!menu && k == SDLK_F1 && ready && g.people.at(id).helm >= 0) {
          g.w.chase = !g.w.chase;
          continue;
        }
        if (!menu && k == SDLK_F4) {
          in.action = Action::Helm;
          tool = Tool::None;
          continue;
        }
        if (!menu && k == SDLK_F6) {
          in.action = Action::DropBomb;
          continue;
        }
        if (k == SDLK_F3)
          weatherOption();
        if (k == SDLK_J)
          effects.toggle();
        if (k == SDLK_F2 && !menu) {
          in.action = Action::ToggleCreative;
          tool = Tool::None;
          continue;
        }
        if (k == SDLK_M)
          music.toggle();
        if (k == SDLK_N)
          music.skip();
        if (k == SDLK_I || k == SDLK_TAB) {
          effects.cue(Cue::Click);
          tool = Tool::None;
          menu = menu ? 0 : isMachine(in.slot) ? in.slot : Generator;
          in.action = Action::None;
          continue;
        }
        if (menu) {
          if (k == SDLK_UP)
            menu = menu == Solar       ? Crate
                   : menu == Generator ? Count - 1
                                       : menu - 1;
          if (k == SDLK_DOWN)
            menu = menu == Crate       ? Solar
                   : menu == Count - 1 ? Generator
                                       : menu + 1;
          if (k == SDLK_LEFT || k == SDLK_RIGHT)
            menu = k == SDLK_RIGHT ? (menu < Solar  ? Solar
                                      : menu < Door ? Door
                                                    : Generator)
                                   : (menu < Solar  ? Door
                                      : menu < Door ? Generator
                                                    : Solar);
          if (k == SDLK_RETURN) {
            in.slot = menu;
            menu = 0;
          }
          if (k == SDLK_ESCAPE)
            menu = 0;
          continue;
        }
        if (k >= SDLK_1 && k <= SDLK_9)
          tool = Tool::None;
        if (k == SDLK_K)
          tool = Tool::Knife;
        if (k == SDLK_Y)
          in.action = Action::Cook;
        if (k == SDLK_U)
          in.action = Action::EatMeal;
        if (ready && g.people.at(id).creative) {
          if (k == SDLK_0)
            tool = tool == Tool::CometRocket ? Tool::EmberRocket
                                             : Tool::CometRocket;
          if (k == SDLK_Z)
            tool = Tool::Pulse;
          if (k == SDLK_X)
            tool = Tool::Nova;
          if (k == SDLK_V)
            tool = Tool::BlastOrb;
        }
        if (k == SDLK_8)
          in.slot = Ingot;
        if (k == SDLK_9)
          in.slot = Plate;
        if (k == SDLK_T)
          in.action = Action::Take;
        if (k == SDLK_Q)
          in.action = Action::Rotate;
        if (k == SDLK_ESCAPE)
          running = false;
        if (k >= SDLK_1 && k <= SDLK_7)
          in.slot = k == SDLK_7 ? Sand : k - SDLK_0;
        if (k == SDLK_H)
          help = !help;
        if (k == SDLK_C)
          in.action = Action::CraftPlanks;
        if (k == SDLK_B)
          in.action = Action::CraftBricks;
        if (k == SDLK_E)
          in.action = Action::Use;
        if (k == SDLK_F)
          in.action = Action::EatBerries;
        if (k == SDLK_R)
          in.action = Action::Drink;
        if (k == SDLK_G)
          in.action = Action::Plant;
        if (k == SDLK_P)
          in.action = Action::BuildPump;
        if (k == SDLK_F5 && db)
          db->save(g);
      }
    }
    if (online) {
      if (!link.pump())
        throw runtime_error(
            "Disconnected. Check unique player name and server.");
      string line;
      while (link.line(line)) {
        istringstream s(line);
        char type;
        s >> type;
        if (type == 'W')
          s >> g.w.seed >> g.w.allowCreative >> g.w.rivers >> g.w.biomes;
        if (type == 'E') {
          Cell p;
          int b;
          if (!(s >> p[0] >> p[1] >> p[2] >> b) || b < 0 || b >= Count)
            throw runtime_error("Invalid edit");
          g.w.put(p, b);
          g.w.pendingEdits.clear();
        }
        if (type == 'M' && !readMachine(s, g.w))
          throw runtime_error("Invalid factory state");
        g.w.machineChanges.clear();
        if (type == 'A' && !readWildlife(s, g.w))
          throw runtime_error("Invalid wildlife snapshot");
        if (type == 'R') {
          Flight f;
          int kind;
          if (!(s >> f.birth >> kind >> f.start[0] >> f.start[1] >>
                f.start[2] >> f.end[0] >> f.end[1] >> f.end[2]))
            throw runtime_error("Invalid effect");
          f.kind = Projectile(kind);
          g.w.flights.push_back(f);
        }
        if (type == 'D' && !readFleet(s, g.w))
          throw runtime_error("Invalid fleet snapshot");
        if (type == 'T') {
          s >> g.clock;
          g.w.time = g.clock;
          erase_if(g.w.flights, [&](auto &f) {
            if (age(g.clock, f.birth) < 36)
              return false;
            g.w.bursts.push_back({f.end, g.clock});
            return true;
          });
          erase_if(g.w.bursts,
                   [&](auto &b) { return age(g.clock, b.start) > 60; });
          pending.clear();
        }
        if (type == 'P') {
          Player p;
          string name;
          if (readState(s, name, p))
            pending[name] = p;
        }
        if (type == '.' && pending.contains(id)) {
          g.people = pending;
          if (!ready) {
            in = g.people[id].in;
            ready = true;
          }
        }
      }
      if (!ready) {
        SDL_Delay(5);
        continue;
      }
    }
    auto &player = g.people.at(id);
    if (player.helm != lastHelm) {
      if (player.helm >= 0) {
        in.yaw = scene == "chase" ? .67 : 0;
        in.pitch = -.26;
        help = false;
      } else if (lastHelm >= 0)
        in.yaw += g.w.ships[lastHelm].yaw;
      lastHelm = player.helm;
    }
    if (player.helm >= 0)
      tool = Tool::None;
    // Held keys are sampled every frame as Move:: bit flags.
    auto keys = SDL_GetKeyboardState(nullptr);
    in.keys = 0;
    if (keys[SDL_SCANCODE_W])
      in.keys |= Move::Forward;
    if (keys[SDL_SCANCODE_S])
      in.keys |= Move::Back;
    if (keys[SDL_SCANCODE_A])
      in.keys |= Move::Left;
    if (keys[SDL_SCANCODE_D])
      in.keys |= Move::Right;
    if (keys[SDL_SCANCODE_SPACE])
      in.keys |= Move::Up;
    if (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT])
      in.keys |= Move::Sprint;
    if (keys[SDL_SCANCODE_LCTRL])
      in.keys |= Move::Down;
    // Creative weapons are dropped when creative mode is switched off.
    if (isWeapon(tool) && !player.creative)
      tool = Tool::None;
    if (menu)
      in.keys = 0;
    auto buttons = SDL_GetMouseState(nullptr, nullptr);
    double now = SDL_GetTicks() / 1000.;
    acc += min(.15, now - prev);
    prev = now;
    while (acc >= 1. / 60) {
      acc -= 1. / 60;
      // Holding a mouse button repeats mining/building every tick (the
      // simulation's cooldown limits the rate). Machines are placed one per
      // click, and wiring only reacts to clicks.
      if (!menu && in.action == Action::None && tool != Tool::Wiring)
        in.action = buttons & SDL_BUTTON_LMASK ? Action::Primary
                    : (buttons & SDL_BUTTON_RMASK) && !isMachine(in.slot)
                        ? Action::Place
                        : Action::None;
      // The held tool changes what the generic actions mean.
      if (tool == Tool::Wiring) {
        if (in.action == Action::Use)
          in.action = Action::WireUse;
        else if (in.action == Action::Rotate)
          in.action = Action::WireRotate;
        else if (in.action == Action::Place)
          in.action = Action::WireDisconnect;
      }
      if (tool != Tool::None && in.action == Action::Primary)
        in.action = primaryAction(tool);
      if (tool != Tool::None && in.action == Action::Place)
        in.action = Action::None; // tools can't build
      player.in = in;
      if (online) {
        ostringstream s;
        s << in.keys << " " << in.yaw << " " << in.pitch << " "
          << int(in.action) << " " << in.slot << "\n";
        link.output += s.str();
      } else {
        player.step(g.w, g.people);
        g.clock = (g.clock + 1) % 72000;
        g.w.advance(g.clock);
        g.w.grow(g.clock);
        g.w.runFactory(g.clock);
        if (g.clock % 300 == 0)
          db->save(g);
      }
      in.action = Action::None;
    }
    player.in = in;
    int w, h;
    SDL_GetWindowSizeInPixels(win, &w, &h);
    if (w < 1 || h < 1) {
      SDL_Delay(20);
      continue;
    }
    effects.update(g, id);
    draw(g, id, w, h, help, menu, tool, scene == "title", nullptr);
    if (capture && ++frames == 32) {
      vector<char> rgb(w * h * 3);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
      if (glGetError())
        throw runtime_error("OpenGL smoke test failed");
      ofstream out("frame.ppm", ios::binary);
      out << "P6\n" << w << " " << h << "\n255\n";
      for (int i = h - 1; i >= 0; i--)
        out.write(rgb.data() + 3 * i * w, w * 3);
      running = false;
    }
    SDL_GL_SwapWindow(win);
    SDL_Delay(1);
  }
  if (db)
    db->save(g);
  else
    link.closeLink();
  effects.close();
  music.skip();
  SDL_GL_DestroyContext(ctx);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
} catch (exception &e) {
  cerr << e.what() << endl;
  return 1;
}
