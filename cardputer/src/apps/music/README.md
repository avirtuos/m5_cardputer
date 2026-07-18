# music

Turns the Cardputer's physical keyboard into a small piano, playing tones through the built-in
speaker.

Launch it from the device's app menu (see the [root README](../../../README.md) for how the
launcher works). Press **ESC** (the top-left `` ` `` key) at any time to return to the menu.

## Key layout

Piano-style, two rows — the home row is the white keys, the row above is the black keys
(sharps), roughly lined up like a real keyboard-piano:

```
 w e   t y u   o p        <- black keys (sharps)
a s d f g h j k l ;       <- white keys
C D E F G A B C D E       <- notes (in the current octave; wraps into the next)
```

- `-` — octave down
- `=` — octave up
(octave range: 1–7; default 4, so `a` starts at middle C)

The on-screen display shows the current octave, the last note played, and a small piano with
each key highlighted briefly as it's pressed.

## How notes are triggered

This is **polyphonic with decay**, not sustain-while-held:

- Every note key press fires a fixed-length (~400 ms) tone and then stops on its own — there's
  no need to hold the key down, and holding it doesn't sustain or retrigger the note.
- Multiple keys pressed together (or in quick succession, while previous notes are still
  decaying) **overlap as a chord** — up to the speaker's 8 virtual channels.
- Because it's decay-based rather than sustain-based, this behaves more like a keyboard/toy
  piano than a real sustained-note synthesizer — quick chords and runs sound great, but you
  can't hold a single note indefinitely.

## Wiring / hardware

No external wiring needed — this app only uses the Cardputer's built-in speaker and keyboard.

## Build & flash

This app is compiled as part of the `cardputer` launcher firmware, not standalone — see the
[root README](../../../README.md) for the full build/flash commands. In short:

```bash
arduino-cli lib install M5Cardputer   # if not already installed

FQBN="esp32:esp32:m5stack_cardputer:CDCOnBoot=cdc,USBMode=hwcdc,FlashSize=8M,PartitionScheme=default_8MB"
arduino-cli compile --fqbn "$FQBN" cardputer
arduino-cli upload -p /dev/ttyACM0 --fqbn "$FQBN" cardputer
```

## Troubleshooting

- **No sound** — check the volume isn't muted at the OS/hardware level; this app calls
  `M5.Speaker.setVolume(180)` on entry. If you've plugged in headphones, sound goes there
  instead of the built-in speaker.
- **Notes sound "cut off" or chords feel thin** — the speaker has 8 virtual channels; playing
  more than 8 overlapping notes at once will start stealing channels from the oldest ones.
- **Wrong notes** — double check the octave shown on screen; `-`/`=` shift it, and it's easy to
  lose track after a few presses.
