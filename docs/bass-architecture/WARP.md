# Warp and the oscillator window (2026-12-20)

Each Advanced oscillator (A, B, C) has one **Warp** and one **Amount**. Warp Off, or Amount 0, is the old sound bit for
bit: all 112 Advanced presets of the bank were rendered before and after, every sample is the same.

| Warp | What Amount does |
|---|---|
| FM | phase modulation by the next oscillator that is on (A takes B, else C; B takes C); with none after it on, by a sine at the oscillator's own pitch |
| Sync | hard sync, 1x to 8x, windowed so the restart does not click |
| Fold | sine folder, 1x to 8x, with 35 % of a sine mixed in (a square would go silent at some amounts) |
| PWM | the duty of any wave, 50 % to 5 % |

- Parameters: `advOscAWarp` / `advOscAWarpAmt` (and B, C), appended last, parameter version 7. They are left out of a saved
  tree when Warp is off, so presets and projects from before this change are unchanged and open with Warp off.
- The modulation target "OSC x PM" is now "OSC x PM/Warp": with a Warp on it moves Amount (LFO, envelopes, velocity).
- PM From / PM stay as they were. Warp works on every wave: basic, wavetable, drawn.
- The warped wave's mean is taken out, so a warp adds at most -34.7 dB of DC; aliasing between the partials is at most
  -47.5 dB at the test's hardest setting.

**The window.** In ADVANCED the OSC A / B / C pages show that oscillator on the screen: one cycle as it plays, the same
wave without Warp behind it, harmonics 1-48, and the name and value of the Warp. It follows the knobs. It says so when the
oscillator is off, when the engine is Classic, and which oscillator drives the FM. The drawn harmonics are within 0.1 dB
of the played ones.

Check: `HPDG_Bass808Snapshot --warp-check [screenshot folder]` (ctest `HPDG808_Warp`).
