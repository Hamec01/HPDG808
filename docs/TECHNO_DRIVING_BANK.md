# Techno Driving bass bank (2026-12-16)

Ten Advanced presets for Techno Driving, from the recipes of the Driving Techno plan (P1): a separate mono sine sub with
its own 3rd / 5th harmonic, and a quiet filtered body (triangle / saw / pulse, LP24) whose lows are cut under the sub.
Rows "Driving - ..." at the end of `BassFactoryPresetsLater.inc` (every older program number stays). Mirrored in HPDG.

| Preset | Role | Body |
|---|---|---|
| Pure Sub | foundation | none |
| Harmonic Roll | roll | sub with H3 0.26, H5 0.07 |
| Analog Offbeat | offbeat | triangle, drive 4 dB |
| Tight Roll | roll | triangle, short decay (sustain 0.46) |
| Driving Saw | roll | saw, filter envelope 1.3 oct, light clip |
| Dark Pulse | pulse | pulse, cutoff 340 Hz |
| Rubber Pulse | offbeat | pulse, slow width motion |
| Warm Legato | pulse | triangle, Legato |
| Texture Body | offbeat | 3-voice saw, stereo above 160 Hz |
| Subless Support | under a sample's own bass | triangle, no sub |

`tools/techno_driving_bank.py <HPDG_Bass808Snapshot.exe> <work folder> [--write <repo> ...]` renders and levels them.

## Measured (132 BPM, A1, the line of each role, plug-in path)

- Reference: the bass loops of three techno packs (140 loops, median / upper quartile of the energy per band). The older
  TC01-TC04 exceed the upper quartile by a summed 18-91 dB above 100 Hz (TC01-TC03: 82-91); the nine full basses by 0-3.
- The plan's starting levels gave nearly pure subs; the bodies were raised to the references' median .. upper quartile.
- -14 dB RMS on the line (Analog Offbeat / Rubber Pulse 1-2 dB lower, held by their peak), Subless Support -23.
- 800 renders (5 notes 28-43, gates 45 / 90 / 230 / 900 ms, velocity 65 / 120, 44.1 / 96 kHz, mixed blocks): peak at most
  -0.8 dBFS, no NaN / Inf, tails 18-55 ms, a 45 ms note as loud as a 900 ms one; the biggest sample step is 5 % of the peak
  (no click). Mono but Texture Body (side -46 dB).

Not done: a listening check by the owner, CPU per preset, a blind comparison with reference tracks.

In HPDG the first nine rotate on Generate in Driving; TC01-TC04 and Subless Support stay in the lane's menu.
