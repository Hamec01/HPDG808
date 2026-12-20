# From SYNTH into ADVANCED (2026-12-20)

After Auto Draw nothing on ADVANCED did anything: the sound plays on the Classic engine, which does not read the Advanced
controls. Now any Advanced control taken by hand moves the sound into Advanced first, as it is.

- `advSynthA` ("SYNTH" on the OSC A page): OSC A plays the whole Classic sound (the SYNTH, SAMPLE, MIX and FILTER tabs with
  the drawn wave, drive and envelope). OSC A's pitch, level, pan, PM and Warp, the filters, the modulation and the FX work
  on it. At the Advanced defaults it is the Classic sound: the 142 Classic presets differ by at most -81 dB.
- Only a hand on a control switches (`Bass808Processor::enterAdvanced`, on the change gesture). Presets, projects and
  automation never do. A sound that already has an Advanced source on comes back as it was.
- SYNTH and DRAW A exclude each other. A Wave or Wavetable picked by hand takes OSC A back for a plain oscillator.
- Controls with nothing to work on are greyed out: OSC A's own wave, unison and phase while it plays the SYNTH sound,
  SAMPLE (that sound has its sample already), and OSC C's PM (an oscillator takes PM only from a later one).
- The LFOs are on two pages, LFO 1-2 and LFO 3-4. Each has its target (To) and Depth there; they use the first matrix slot
  with that LFO as its source, so the MOD pages show the same.
- The parameter is appended last and left out of a saved tree when it is off: older presets and projects are unchanged.

Check: `HPDG_Bass808Snapshot --advanced-switch-check [screenshot folder]` (ctest `HPDG808_AdvancedSwitch`).
