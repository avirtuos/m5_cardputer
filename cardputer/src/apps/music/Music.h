// Music app
//
// Turns the physical keyboard into a small piano: the home row is white keys,
// the row above is the black keys/sharps, laid out like a real keyboard-piano
// so the shapes roughly line up. '-'/'=' shift the octave down/up.
//
// Voicing is "polyphonic + decay": every key press fires a short, fixed-length
// tone through the speaker (no need to track key-release), and multiple keys
// pressed together/in quick succession overlap as a chord (up to the speaker's
// 8 virtual channels). See README.md in this folder for the full key layout.
//
// Press ESC (handled by the launcher) to return to the app menu.

#pragma once
#include "../../App.h" // src/App.h

class Music : public App {
public:
  const char* name() const override { return "music"; }
  void onEnter(M5Canvas& canvas) override;
  void onExit() override;
  void loop(M5Canvas& canvas) override;

  // Public so the note-map arrays at file scope in Music.cpp can size against it.
  static constexpr int NUM_NOTE_KEYS = 17; // chars in kNoteChars/kNoteOffsets

private:
  static constexpr uint32_t NOTE_DURATION_MS = 400; // length of each triggered tone
  static constexpr uint32_t KEY_FLASH_MS     = 150;  // on-screen key highlight duration
  static constexpr int      MIN_OCTAVE       = 1;
  static constexpr int      MAX_OCTAVE       = 7;
  static constexpr int      DEFAULT_OCTAVE   = 4;

  int octave = DEFAULT_OCTAVE;
  char lastNoteChar = 0; // last note letter triggered, for the on-screen readout

  // Per-note-key "lit until" timestamp, indexed the same as kNoteChars/kNoteOffsets,
  // used to briefly highlight the on-screen key after it's played.
  uint32_t litUntilMs[NUM_NOTE_KEYS] = {0};

  // Set of note-key characters held last frame, so we only trigger a tone on the
  // rising edge of a press (not once for every loop iteration the key is held).
  bool prevHeld[NUM_NOTE_KEYS] = {false};

  bool prevMinus = false, prevPlus = false; // edge-detect for octave shift keys

  void handleKeys();
  void drawScreen(M5Canvas& canvas);
  static int noteIndexForChar(char c);
  static float frequencyFor(int semitoneOffset, int octaveNum);
};
