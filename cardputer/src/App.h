// App.h
//
// Shared interface every launcher "app" implements. The launcher (cardputer.ino)
// owns a single full-screen M5Canvas and hands it to whichever app is active --
// apps don't allocate their own sprite (no PSRAM on this board, so one shared
// ~65KB canvas is much cheaper than one per app).
//
// The launcher also owns ESC handling: pressing ESC calls onExit() on the active
// app and returns to the menu. Apps never need to check for ESC themselves.
//
// See CLAUDE.md at the repo root for the full "how to add a new app" recipe.

#pragma once
#include <M5Cardputer.h>

class App {
public:
  virtual ~App() {}

  // Short name shown in the launcher menu.
  virtual const char* name() const = 0;

  // Called once when the app is launched from the menu. Use this to (re)initialize
  // any state/peripherals (e.g. begin a UART, reset counters) so re-entering the
  // app after a previous run starts clean.
  virtual void onEnter(M5Canvas& canvas) {}

  // Called once when the user presses ESC to leave the app. Use this to release
  // any peripherals the app claimed (e.g. end a UART, stop audio).
  virtual void onExit() {}

  // Called once per main-loop iteration while this app is active. Do NOT call
  // M5Cardputer.update() here -- the launcher already calls it exactly once per
  // loop before dispatching to the active app.
  virtual void loop(M5Canvas& canvas) = 0;
};
