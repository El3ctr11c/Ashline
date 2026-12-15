#include "client/menu.hpp"
#include "render/gfx.hpp"
#include "sim/input.hpp"
#include <SDL3/SDL_opengl.h>
#include <fstream>
using namespace std;
void Options::load() {
  ifstream f("ashline.cfg");
  Options o;
  if (f >> o.music >> o.effects >> o.sensitivity >> o.low >> o.fullscreen &&
      o.music >= 0 && o.music <= 100 && o.effects >= 0 && o.effects <= 100 &&
      o.sensitivity >= 10 && o.sensitivity <= 250) {
    // Added later, so older settings files may not have it.
    if (!(f >> o.pixels) || o.pixels < 1 || o.pixels > 4)
      o.pixels = Options{}.pixels;
    if (!(f >> o.creativeSpeed) || o.creativeSpeed < Input::minSpeed ||
        o.creativeSpeed > Input::maxSpeed)
      o.creativeSpeed = 100;
    *this = o;
  }
}
void Options::save() const {
  ofstream("ashline.cfg") << music << " " << effects << " " << sensitivity
                          << " " << low << " " << fullscreen << " " << pixels
                          << " " << creativeSpeed << "\n";
}
static vector<SavedWorld> availableMaps() {
  const char *base = SDL_GetBasePath();
  return savedMaps("maps",
                   filesystem::path(base ? base : ".") / "bundled-maps");
}
void Frontend::open(Page p) {
  draggingSpeed = false;
  page = p;
  row = offset = 0;
  closed = false;
  message.clear();
  replace = true;
  confirmDelete = -1;
  if (p == Create)
    seed = to_string(rollSeed());
  if (p == Library)
    saves = savedWorlds("worlds");
  if (p == Maps)
    saves = availableMaps();
}
int Frontend::count() const {
  switch (page) {
  case Create:
    return 5;
  case Library:
  case Maps:
    return min(5, int(saves.size()) - offset) + 2;
  case Scenarios:
    return 7;
  case Paused:
    return solo ? 6 : 4;
  case Home:
    return 7;
  case Settings:
    return 8;
  default:
    return 6;
  }
}
static float scaleFor(int w, int h) { return min(w / 854.f, h / 540.f); }
void Frontend::event(SDL_Event &e, SDL_Window *win) {
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP ||
      e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    draggingSpeed = false;
  bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
               e.button.button == SDL_BUTTON_LEFT;
  int direction = 1;
  SDL_Keycode key = 0;
  if (click || e.type == SDL_EVENT_MOUSE_MOTION) {
    int w, h;
    SDL_GetWindowSize(win, &w, &h);
    float scale = scaleFor(w, h);
    if (scale <= 0)
      return;
    float x = ((click ? e.button.x : e.motion.x) - w * .5f) / scale + 400;
    float y = ((click ? e.button.y : e.motion.y) - h * .5f) / scale + 240;
    if (page == Settings && click && x >= 224 && x <= 318 &&
        y >= 115 + 6 * rowHeight() && y < 115 + 7 * rowHeight())
      draggingSpeed = true;
    if (draggingSpeed) {
      row = 6;
      // The slider is logarithmic: each step along it multiplies the
      // speed by the same amount, so slow speeds are as easy to pick as
      // fast ones.
      float fraction = clamp((x - 224) / 94.f, 0.f, 1.f);
      double speed = Input::minSpeed *
                     pow(double(Input::maxSpeed) / Input::minSpeed, fraction);
      options.creativeSpeed =
          clamp(5 * int(speed / 5 + .5), Input::minSpeed, Input::maxSpeed);
      return;
    }
    if (x < 26 || x > 425 || y < 115 || y >= 115 + rowHeight() * count())
      return;
    row = int(y - 115) / rowHeight();
    if (!click)
      return;
    direction = x < 322 ? -1 : 1;
    key = SDLK_RETURN;
    // My Worlds / Custom Maps: the X at the right end of a row deletes it.
    if (listing() && x >= 392 && row < count() - 2 &&
        !saves[offset + row].bundled)
      key = SDLK_DELETE;
  } else if (e.type == SDL_EVENT_KEY_DOWN) {
    key = e.key.key;
    if (e.key.repeat && key != SDLK_BACKSPACE && key != SDLK_LEFT &&
        key != SDLK_RIGHT)
      return;
  } else
    return;
  message.clear();
  if (key == SDLK_ESCAPE || key == SDLK_F10) {
    if (key == SDLK_F10 && page != Settings)
      open(Settings);
    else if (playing && page == Paused)
      closed = true; // Esc again resumes
    else if (playing)
      open(Paused);
    else if (page == Home)
      quit = true;
    else
      open(Home);
    return;
  }
  if (key == SDLK_F3) {
    options.low = !options.low;
    return;
  }
  if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_TAB) {
    row = (row + (key == SDLK_UP ? count() - 1 : 1)) % count();
    confirmDelete = -1;
    return;
  }
  // My Worlds / Custom Maps: Delete (or the X) asks first; Enter or
  // Delete again on the same one confirms, and anything else cancels.
  if (listing()) {
    bool world = row < count() - 2 && !saves[offset + row].bundled;
    int index = offset + row;
    bool del = key == SDLK_DELETE || key == SDLK_BACKSPACE || key == SDLK_X;
    bool confirm = world && confirmDelete == index &&
                   (del || key == SDLK_RETURN || key == SDLK_KP_ENTER);
    if (confirm) {
      string name = saves[index].name;
      bool gone = deleteWorld(saves[index].file);
      saves = page == Maps ? availableMaps() : savedWorlds("worlds");
      confirmDelete = -1;
      int pages = max(1, (int(saves.size()) + 4) / 5);
      offset = min(offset, 5 * (pages - 1));
      row = min(row, count() - 1);
      message = gone ? name + " DELETED" : "COULD NOT DELETE " + name;
      return;
    }
    confirmDelete = -1;
    if (del && world) {
      confirmDelete = index;
      return;
    }
  }
  if (page == Create) {
    if (key == SDLK_R) {
      seed = to_string(rollSeed());
      replace = true;
      return;
    }
    if (row == 0) {
      if (key == SDLK_V && (e.key.mod & SDL_KMOD_CTRL)) {
        char *text = SDL_GetClipboardText();
        if (text && parseSeed(text)) {
          seed = text;
          replace = true;
        } else
          message = "INVALID SEED";
        SDL_free(text);
        return;
      }
      if (key == SDLK_BACKSPACE || key == SDLK_DELETE) {
        if (replace || key == SDLK_DELETE)
          seed.clear();
        else if (!seed.empty())
          seed.pop_back();
        replace = false;
        return;
      }
      if (key >= SDLK_KP_1 && key <= SDLK_KP_9)
        key = SDLK_1 + key - SDLK_KP_1;
      if (key == SDLK_KP_0)
        key = SDLK_0;
      if ((key >= SDLK_0 && key <= SDLK_9) || key == SDLK_MINUS) {
        if (replace)
          seed.clear();
        replace = false;
        if (seed.size() < 11)
          seed += char(key);
        return;
      }
    }
  }
  if (key == SDLK_LEFT)
    direction = -1;
  bool adjust = key == SDLK_LEFT || key == SDLK_RIGHT;
  if (!adjust && key != SDLK_RETURN && key != SDLK_KP_ENTER)
    return;
  if (page == Home && !adjust) {
    if (row == 0)
      open(Create);
    else if (row == 1)
      open(Library);
    else if (row == 2)
      open(Maps);
    else if (row == 3)
      choice = "solo.db";
    else if (row == 4)
      open(Scenarios);
    else if (row == 5)
      open(Settings);
    else
      quit = true;
  } else if (page == Paused && !adjust) {
    if (row == 0)
      closed = true;
    else if (row == 1)
      open(Settings);
    else if (solo && row == 2) {
      toggleDaylight = true;
      closed = true;
    } else if (solo && row == 3)
      exportMap = true; // the client saves it and sets `message`
    else if (row == count() - 2)
      toTitle = true;
    else
      quit = true;
  } else if (page == Scenarios && !adjust) {
    if (row == 6)
      open(Home);
    else
      choice = array{"--relay",    "--river", "--lab",
                     "--workshop", "--front", "--atlas"}[row];
  } else if (listing()) {
    if (row == count() - 1 && !adjust)
      open(Home);
    else if (adjust || row == count() - 2) {
      int pages = max(1, (int(saves.size()) + 4) / 5);
      offset = 5 * ((offset / 5 + direction + pages) % pages);
      row = 0;
    } else if (page == Library)
      choice = saves[offset + row].file;
    else // a map: start a new world from a copy of it
      try {
        choice = worldFromMap(saves[offset + row].file, "worlds");
      } catch (const exception &) {
        message = "COULD NOT OPEN THIS MAP";
      }
  } else if (page == Create) {
    if (row == 2)
      creative = !creative;
    else if (!adjust && row == 0) {
      replace = true;
      if (!click)
        row = 3;
    } else if (!adjust && row == 1) {
      seed = to_string(rollSeed());
      replace = true;
    } else if (!adjust && row == 3) {
      if (!parseSeed(seed)) {
        message = "USE A SIGNED 32 BIT INTEGER";
        return;
      }
      try {
        choice = nextWorld("worlds", *parseSeed(seed)).file;
        creating = true;
      } catch (const filesystem::filesystem_error &) {
        message = "CANNOT CREATE WORLD FOLDER";
      }
    } else if (!adjust && row == 4)
      open(Home);
  } else if (page == Settings) {
    if (row == 0)
      options.music = clamp(options.music + direction * 5, 0, 100);
    if (row == 1)
      options.effects = clamp(options.effects + direction * 5, 0, 100);
    if (row == 2)
      options.sensitivity =
          clamp(options.sensitivity + direction * 10, 10, 250);
    if (row == 3) // OFF, 2X, 3X, 4X and round again
      options.pixels = (options.pixels - 1 + direction + 4) % 4 + 1;
    if (row == 4)
      options.low = !options.low;
    if (row == 5)
      options.fullscreen = !options.fullscreen;
    if (row == 6)
      options.creativeSpeed =
          Input::stepSpeed(options.creativeSpeed, direction);
    if (row == 7 && !adjust)
      open(playing ? Paused : Home);
  }
}
static void preview(int seed) {
  static optional<int> last;
  static array<int, 72 * 72> pixels;
  if (last != seed) {
    World w; // with the terrain a new world gets (store.cpp)
    w.richTerrain = w.groves = w.coasts = w.climate = w.tallPines = w.cities =
        w.burnt = w.warZones = true;
    w.seed = seed;
    last = seed;
    for (int j = 0; j < 72; ++j)
      for (int i = 0; i < 72; ++i) {
        int x = (i - 36) * 12, z = (j - 36) * 12;
        int h = w.height(x, z);
        // One colour per Biome, in the enum's order.
        int c =
            array{0x477960, 0xd2e7e6, 0xd3a259, 0x898182, 0x98b963,
                  0x2f5c3e, 0xb4c46a, 0x55663f, 0xbfa463, 0x2a5f78,
                  0xe0d3a0, 0x5e9a5a, 0x6e6b68, 0x3e3934}[int(w.biome(x, z))];
        if (w.bank(x, z) < 1 || (h + 1 < WaterLevel && w.water(x, z)))
          c = h < 12 ? 0x245a7a : 0x397eaa;
        else if (h > 37)
          c = 0xe3e7df;
        double light =
            clamp(.82 + .024 * (h - w.height(x - 6, z - 6)) + .006 * (h - 16),
                  .52, 1.1);
        pixels[j * 72 + i] = int((c >> 16) * light) * 65536 +
                             int(((c >> 8) & 255) * light) * 256 +
                             int((c & 255) * light);
      }
  }
  for (int j = 0; j < 72; j++)
    for (int i = 0; i < 72; i++)
      rect(476 + i * 4, 91 + j * 4, 4, 4, pixels[j * 72 + i]);
  rect(610, 235, 24, 3, 0xff592c);
  rect(621, 225, 3, 24, 0xff592c);
  rect(619, 233, 7, 7, 0xfffadc);
}
void Frontend::draw(int w, int h) const {
  const int paper = 0xfff3d8, gold = 0xffb64e, mint = 0x83d8c5, ink = 0x101e22;
  float scale = scaleFor(w, h);
  glPushMatrix();
  glTranslated(w * .5, h * .5, 0);
  glScalef(scale, scale, 1);
  glTranslated(-400, -240, 0);
  rect(0, 0, 450, 480, ink, .95);
  rect(0, 0, 450, 4, gold);
  label(29, 24,
        array{"ASHLINE", "NEW WORLD", "MY WORLDS", "SCENARIOS", "SETTINGS",
              "PAUSED", "CUSTOM MAPS"}[page],
        paper, 6);
  label(30, 84,
        array{"LOCAL PLAY", "TERRAIN SEED / 32 BIT", "LOCAL SAVES",
              "PRACTICE WORLDS", "AUDIO / INPUT / VIDEO",
              "PROGRESS SAVES WHEN YOU QUIT", "SHARED MAP FILES"}[page],
        mint);
  vector<string> rows;
  if (page == Home)
    rows = {"NEW WORLD", "MY WORLDS", "CUSTOM MAPS", "SURVIVAL / MAIN SAVE",
            "SCENARIOS", "SETTINGS",  "QUIT"};
  if (page == Paused) {
    rows = {"RESUME", "SETTINGS", "QUIT TO TITLE", "QUIT GAME"};
    if (solo)
      rows.insert(rows.begin() + 2,
                  {night ? "SWITCH TO DAY" : "SWITCH TO NIGHT", "EXPORT MAP"});
  }
  if (page == Scenarios)
    rows = {"RELAY YARD", "RIVER VALLEY", "CREATIVE LAB", "WORKSHOP",
            "SKY FRONT",  "ATLAS",        "BACK"};
  if (page == Create)
    rows = {"SEED   " + (seed.empty() ? "TYPE SEED" : seed), "REROLL SEED    R",
            creative ? "MODE   CREATIVE" : "MODE   SURVIVAL", "CREATE WORLD",
            "BACK"};
  if (listing()) {
    for (int j = offset; j < min(offset + 5, int(saves.size())); j++)
      rows.push_back(confirmDelete == j
                         ? "DELETE " + saves[j].name + "?"
                         : saves[j].name + "   " + to_string(saves[j].seed));
    rows.push_back(saves.empty()
                       ? page == Maps ? "NO MAPS YET" : "NO SAVED WORLDS"
                       : "PAGE " + to_string(offset / 5 + 1) + " / " +
                             to_string((saves.size() + 4) / 5));
    rows.push_back("BACK");
  }
  if (page == Settings)
    rows = {"MUSIC",
            "SOUND FX",
            "MOUSE SPEED",
            options.pixels == 1
                ? string("PIXELS    OFF")
                : "PIXELS    " + to_string(options.pixels) + "X",
            options.low ? "WEATHER   REDUCED" : "WEATHER   FULL",
            options.fullscreen ? "DISPLAY   FULLSCREEN" : "DISPLAY   WINDOWED",
            "CREATIVE SPEED",
            "BACK"};
  for (int i = 0; i < count(); i++) {
    int y = 115 + i * rowHeight();
    if (i == row) {
      rect(24, y, 402, rowHeight() - 3, 0x354c47);
      rect(24, y, 4, rowHeight() - 3, gold);
    }
    bool asking = listing() && confirmDelete == offset + i;
    if (asking)
      rect(24, y, 402, rowHeight() - 3, 0x6b2a24);
    label(41, y + 12, rows[i], asking ? paper : i == row ? gold : paper);
    if (listing() && i < count() - 2 && !asking &&
        !saves[offset + i].bundled) // the delete button
      label(400, y + 12, "X", i == row ? 0xff6a55 : 0x8a6a62);
    if (page == Settings && i == 6) {
      int speed = options.creativeSpeed;
      float fill = 94.f * log(double(speed) / Input::minSpeed) /
                   log(double(Input::maxSpeed) / Input::minSpeed);
      rect(224, y + 16, 94, 5, 0x4d6769);
      rect(224, y + 16, fill, 5, mint);
      rect(221 + fill, y + 11, 6, 15, gold);
      label(211, y + 12, "-", gold);
      label(329, y + 12, speedLabel(speed), paper);
      label(397, y + 12, "+", gold);
    }
    if (page == Settings && i < 3) {
      int value = array{options.music, options.effects, options.sensitivity}[i];
      rect(196, y + 17, 85, 5, 0x4d6769);
      rect(196, y + 17, 85.f * value / (i == 2 ? 250 : 100), 5, mint);
      label(300, y + 12, "-", gold);
      label(328, y + 12, to_string(value), paper);
      label(397, y + 12, "+", gold);
    }
  }
  rect(28, 417, 392, 1, 0x49615e);
  string hint = page == Paused     ? "UP/DOWN   ENTER   ESC RESUME"
                : page == Create   ? "TYPE SEED   R RANDOM   ESC BACK"
                : page == Settings ? "LEFT/RIGHT ADJUST   ESC BACK"
                : page == Library  ? "ENTER LOAD   DEL DELETE"
                : page == Maps     ? "ENTER PLAY   ESC BACK"
                                   : "UP/DOWN   ENTER   ESC";
  if (listing() && confirmDelete >= 0)
    hint = "ENTER TO DELETE   UP/DOWN KEEP";
  label(28, 439, message.empty() ? hint : message,
        message.empty() ? paper : gold);
  if (page == Create) {
    rect(458, 0, 324, 480, ink, .94);
    rect(458, 0, 324, 4, mint);
    label(476, 28, "WORLD PREVIEW", paper, 3);
    label(476, 65, "NORTH UP    648 X 648", mint);
    if (auto v = parseSeed(seed))
      preview(*v);
    else
      label(488, 211, "INVALID SEED", gold);
    label(476, 402, "+ SPAWN", gold);
    label(476, 439, "SEPARATE SAVE", mint);
  } else if (page == Settings) {
    rect(458, 0, 330, 212, ink, .93);
    rect(458, 0, 330, 4, mint);
    label(477, 26, playing ? "CURRENT WORLD" : "PREFERENCES", paper, 3);
    label(477, 76,
          playing ? "SEED  " + to_string(activeSeed) : "SAVED AUTOMATICALLY",
          gold);
    label(477, 123, "F10   SETTINGS", mint);
    label(477, 158, "F3    WEATHER FX", mint);
  } else if (page == Maps) {
    rect(458, 0, 324, 290, ink, .93);
    rect(458, 0, 324, 4, mint);
    label(476, 26, "HOW MAPS WORK", paper, 3);
    // At this size 25 characters fit across the panel.
    int y = 70;
    for (auto [text, c] : {pair{"PLAYING A MAP STARTS", mint},
                           {"A NEW WORLD FROM IT.", mint},
                           {"", 0},
                           {"PAUSE / EXPORT MAP SAVES", paper},
                           {"YOUR WORLD AS A MAP.", paper},
                           {"PLAYERS START WHERE", paper},
                           {"YOU STOOD.", paper},
                           {"", 0},
                           {"SHARE .ASHMAP FILES", gold},
                           {"FROM THE MAPS FOLDER.", gold}}) {
      label(476, y, text, c);
      y += *text ? 22 : 12;
    }
  } else if (page == Home) {
    rect(461, 387, 319, 93, ink, .88);
    label(479, 406, "F10  SETTINGS", mint);
    label(479, 441, "MOUSE OR ARROW KEYS", paper);
  }
  glPopMatrix();
}
