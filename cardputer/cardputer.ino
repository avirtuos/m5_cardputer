// cardputer
//
// App launcher for the M5Stack Cardputer ADV. Boots into a menu listing every
// available app; Enter launches the highlighted one; ESC (the top-left "`"
// key) returns to the menu from inside any app.
//
// Adding a new app: create cardputer/src/apps/<name>/<Name>.h/.cpp implementing
// App (see src/App.h), #include it below, and add an instance to `apps[]`.
// See /CLAUDE.md at the repo root for the full recipe and hardware reference.

#include "src/App.h"
#include "src/apps/wave_detector/WaveDetector.h"
#include "src/apps/music/Music.h"

static WaveDetector waveDetectorApp;
static Music musicApp;

// Every available app, in the order shown in the menu.
static App* apps[] = { &waveDetectorApp, &musicApp };
static constexpr int NUM_APPS = sizeof(apps) / sizeof(apps[0]);

enum class LauncherState { MENU, APP };

static M5Canvas canvas(&M5.Display);
static LauncherState state = LauncherState::MENU;
static int menuIndex = 0;
static App* currentApp = nullptr;

static bool escHeldPrev = false;

// Cardputer's top-left key has no dedicated ESC flag -- it reports as the
// backtick character. isKeyPressed() is level-based (true the whole time the
// key is held), so we edge-detect it ourselves to fire exactly once per press.
static bool escPressedEdge() {
  bool down = M5Cardputer.Keyboard.isPressed() && M5Cardputer.Keyboard.isKeyPressed('`');
  bool edge = down && !escHeldPrev;
  escHeldPrev = down;
  return edge;
}

// Battery percent + charging indicator, bottom-right of the menu screen.
// getBatteryLevel() returns -1 if the level can't be read.
static void drawBatteryStatus(int W, int H) {
  int battLevel = M5.Power.getBatteryLevel();
  bool charging = M5.Power.isCharging() == m5::Power_Class::is_charging;

  char battStr[16];
  if (battLevel >= 0) {
    snprintf(battStr, sizeof(battStr), "%s%d%%", charging ? "+" : "", battLevel);
  } else {
    snprintf(battStr, sizeof(battStr), "batt --");
  }

  canvas.setTextSize(1);
  canvas.setTextColor(charging ? TFT_GREEN : TFT_WHITE);
  canvas.setCursor(W - canvas.textWidth(battStr) - 2, H - 9);
  canvas.print(battStr);
}

static void drawMenu() {
  const int W = canvas.width();
  const int H = canvas.height();
  canvas.fillScreen(TFT_BLACK);

  canvas.setTextSize(1);
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(2, 1);
  canvas.print("CARDPUTER");
  canvas.setTextColor(TFT_DARKGREY);
  const char* hint = ";/.:move ENTER:open";
  canvas.setCursor(W - canvas.textWidth(hint) - 2, 1);
  canvas.print(hint);

  canvas.drawFastHLine(0, 11, W, TFT_NAVY);

  const int rowH = 16;
  int y = 18;
  for (int i = 0; i < NUM_APPS; ++i) {
    bool sel = (i == menuIndex);
    if (sel) {
      canvas.fillRect(0, y - 2, W, rowH, TFT_NAVY);
    }
    canvas.setTextSize(1);
    canvas.setTextColor(sel ? TFT_CYAN : TFT_WHITE);
    canvas.setCursor(6, y);
    canvas.printf("%s %s", sel ? ">" : " ", apps[i]->name());
    y += rowH;
  }

  drawBatteryStatus(W, H);

  canvas.pushSprite(0, 0);
}

// Reads menu navigation/launch keys. Uses the same isChange()+isPressed() edge
// idiom the apps use for typed input, so a key only registers once per press.
static void handleMenuKeys() {
  if (!M5Cardputer.Keyboard.isChange()) return;
  if (!M5Cardputer.Keyboard.isPressed()) return;

  auto st = M5Cardputer.Keyboard.keysState();
  for (char c : st.word) {
    if (c == '.') {
      menuIndex = (menuIndex + 1) % NUM_APPS;
    } else if (c == ';') {
      menuIndex = (menuIndex - 1 + NUM_APPS) % NUM_APPS;
    }
  }
  if (st.enter) {
    currentApp = apps[menuIndex];
    currentApp->onEnter(canvas);
    state = LauncherState::APP;
  }
}

void setup() {
  auto cfg = M5.config();
  // Leave cfg.external_imu / cfg.external_rtc FALSE: otherwise M5.begin() claims
  // the Grove pins (G1/G2) for I2C and wave_detector's GPS UART goes dark.
  M5Cardputer.begin(cfg, true); // true = enable the physical keyboard

  M5.Display.setRotation(1); // landscape, 240x135
  canvas.createSprite(M5.Display.width(), M5.Display.height());

  drawMenu();
}

void loop() {
  M5Cardputer.update(); // updates M5 (buttons/etc) AND the keyboard state --
                        // apps must not call this again.

  if (state == LauncherState::APP) {
    if (escPressedEdge()) {
      currentApp->onExit();
      currentApp = nullptr;
      state = LauncherState::MENU;
      drawMenu();
      return;
    }
    currentApp->loop(canvas);
    return;
  }

  // MENU state.
  escPressedEdge(); // keep the edge-tracker in sync even while in the menu
  handleMenuKeys();
  drawMenu();
}
