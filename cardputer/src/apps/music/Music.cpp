#include "Music.h"

namespace {

// Piano-style two-row layout. Index order below is shared by every parallel
// array (kNoteChars[i] <-> kNoteOffsets[i] <-> kIsBlack[i] <-> Music::litUntilMs[i]).
//
//   w e   t y u   o p        <- black keys (sharps)
//  a s d f g h j k l ;       <- white keys
//
// Offsets are semitones above the octave's C, so this spans just over an
// octave (C up through the E of the next octave).
const char  kNoteChars[Music::NUM_NOTE_KEYS]   = {'a','w','s','e','d','f','t','g','y','h','u','j','k','o','l','p',';'};
const int   kNoteOffsets[Music::NUM_NOTE_KEYS] = { 0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15, 16 };
const bool  kIsBlack[Music::NUM_NOTE_KEYS]     = {false,true,false,true,false,false,true,false,true,false,true,false,false,true,false,true,false};

const char* kChromaticNames[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

} // namespace

int Music::noteIndexForChar(char c) {
  for (int i = 0; i < NUM_NOTE_KEYS; ++i) {
    if (kNoteChars[i] == c) return i;
  }
  return -1;
}

float Music::frequencyFor(int semitoneOffset, int octaveNum) {
  int midi = 12 * (octaveNum + 1) + semitoneOffset; // MIDI 60 = C4 when octaveNum==4
  return 440.0f * powf(2.0f, (midi - 69) / 12.0f);
}

void Music::onEnter(M5Canvas& canvas) {
  M5.Speaker.setVolume(180);
  octave = DEFAULT_OCTAVE;
  lastNoteChar = 0;
  memset(litUntilMs, 0, sizeof(litUntilMs));
  memset(prevHeld, 0, sizeof(prevHeld));
  prevMinus = prevPlus = false;
}

void Music::onExit() {
  M5.Speaker.stop();
}

void Music::handleKeys() {
  bool heldNow[NUM_NOTE_KEYS] = {false};

  if (M5Cardputer.Keyboard.isPressed()) {
    auto st = M5Cardputer.Keyboard.keysState();

    // Note keys: trigger a tone on the rising edge of each key (not every
    // frame it's held), so a held key doesn't retrigger continuously.
    for (char c : st.word) {
      int idx = noteIndexForChar(c);
      if (idx >= 0) heldNow[idx] = true;
    }
    for (int i = 0; i < NUM_NOTE_KEYS; ++i) {
      if (heldNow[i] && !prevHeld[i]) {
        float freq = frequencyFor(kNoteOffsets[i], octave);
        M5.Speaker.tone(freq, NOTE_DURATION_MS, -1, false); // auto channel, don't stop others -> chords
        lastNoteChar = kNoteChars[i];
        litUntilMs[i] = millis() + KEY_FLASH_MS;
      }
    }

    // Octave shift keys, also edge-triggered.
    bool minusNow = false, plusNow = false;
    for (char c : st.word) {
      if (c == '-') minusNow = true;
      if (c == '=') plusNow = true;
    }
    if (minusNow && !prevMinus) octave = max(MIN_OCTAVE, octave - 1);
    if (plusNow && !prevPlus)   octave = min(MAX_OCTAVE, octave + 1);
    prevMinus = minusNow;
    prevPlus  = plusNow;
  } else {
    prevMinus = prevPlus = false;
  }

  memcpy(prevHeld, heldNow, sizeof(prevHeld));
}

void Music::drawScreen(M5Canvas& canvas) {
  const int W = canvas.width();
  const int H = canvas.height();
  canvas.fillScreen(TFT_BLACK);

  canvas.setTextSize(1);
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(2, 1);
  canvas.print("MUSIC");
  canvas.setTextColor(TFT_DARKGREY);
  const char* hint = "ESC:menu";
  canvas.setCursor(W - canvas.textWidth(hint) - 2, 1);
  canvas.print(hint);

  canvas.setTextColor(TFT_YELLOW);
  canvas.setCursor(2, 12);
  canvas.printf("Octave %d  (-/=)", octave);

  canvas.setTextColor(TFT_CYAN);
  canvas.setCursor(2, 22);
  if (lastNoteChar != 0) {
    int idx = noteIndexForChar(lastNoteChar);
    int chroma = ((kNoteOffsets[idx] % 12) + 12) % 12;
    canvas.printf("Last: %-2s%d", kChromaticNames[chroma], octave + (kNoteOffsets[idx] / 12));
  } else {
    canvas.print("Last: --");
  }

  // On-screen piano: 10 white keys across the bottom, black keys overlapping
  // the boundary where the real instrument would have one.
  const int numWhite = 10;
  const int pianoY = 40, pianoH = H - pianoY - 2;
  const int whiteW = (W - 4) / numWhite;
  const int blackW = whiteW * 3 / 5;
  const int blackH = pianoH * 3 / 5;

  uint32_t now = millis();

  // White keys first (so black keys draw on top).
  int whiteCol = 0;
  for (int i = 0; i < NUM_NOTE_KEYS; ++i) {
    if (kIsBlack[i]) continue;
    int x = 2 + whiteCol * whiteW;
    bool lit = now < litUntilMs[i];
    canvas.fillRect(x, pianoY, whiteW - 1, pianoH, lit ? TFT_CYAN : TFT_WHITE);
    canvas.drawRect(x, pianoY, whiteW - 1, pianoH, TFT_DARKGREY);
    canvas.setTextColor(TFT_BLACK);
    canvas.setCursor(x + whiteW / 2 - 3, pianoY + pianoH - 9);
    canvas.print(kNoteChars[i]);
    ++whiteCol;
  }

  // Black keys, aligned above the white column matching each key's index.
  whiteCol = 0;
  for (int i = 0; i < NUM_NOTE_KEYS; ++i) {
    if (kIsBlack[i]) {
      // Centered on the boundary between the white column just drawn and the
      // next one, matching where a real piano's black key sits.
      int x = 2 + whiteCol * whiteW - blackW / 2;
      bool lit = now < litUntilMs[i];
      canvas.fillRect(x, pianoY, blackW, blackH, lit ? TFT_YELLOW : TFT_BLACK);
      canvas.setTextColor(lit ? TFT_BLACK : TFT_WHITE);
      canvas.setCursor(x + blackW / 2 - 3, pianoY + blackH - 9);
      canvas.print(kNoteChars[i]);
    } else {
      ++whiteCol;
    }
  }

  canvas.pushSprite(0, 0);
}

void Music::loop(M5Canvas& canvas) {
  handleKeys();
  drawScreen(canvas);
}
