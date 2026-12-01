# DnB bass presets: Liquid L01–L16, Dancefloor D01–D11 (2026-11-30)

`tools/dnb_presets.py` is the canonical source of these rows of `Source/Bass808/BassFactoryPresetsLater.inc`. It holds
the recipes, renders them, measures them, levels them and writes the rows. To change a sound, change its recipe and run:

```
python -I tools/dnb_presets.py <HPDG_Bass808Snapshot.exe> <work> --style liquid|dancefloor --refs <profile.json> --write
```

- **Liquid.** Every `Liquid - ` row of Later.inc is replaced. The four fitted `Liquid - ` presets of
  `BassFactoryPresets.inc` stay unchanged.
- **Dancefloor.** Only the rows named by D01–D11 are replaced. The released Dancefloor rows stay unchanged.

The file is append-only, so no saved programme number moves. HPDG holds the same file.

- **Liquid in HPDG.** The Sub808 rotation takes every `Liquid - ` preset: 20 sounds, each played 3 times over 60 seeds.
- **Dancefloor in HPDG.** The generator chooses a sound family for Mid Bass A / B. Each family now holds several
  presets, and the seed picks one (`assignMidBassSoundsLocked`). Over 60 seeds:
  - Mid Bass A plays 9 sounds (5 before);
  - Mid Bass B plays 7 sounds (4 before);
  - Sub808 plays 7 sounds (5 before).
  - Check: `HPDG_GenerationQualityLab --dnb-bass-presets`.

## Method

Each recipe goes through the whole plugin path: `--adv-render`, 48 kHz, 256-sample blocks.

- **Phrases.**
  - Liquid: 172 BPM, A1 F1 C2 G1, G1 held a bar.
  - Dancefloor: 174 BPM, a rolling F minor line in the C#1–F1 register, C#1 held a bar.
- **Checks.**
  - No NaN, no clipped sample.
  - DC: measured over a whole number of periods of the held note. A whole-file mean counts the first half-waves of
    every note start as offset: the released Sub Heavy read 2e-3 by it.
  - Peak under −1 dBFS.
  - Pitch.
    - Subs: zero crossings of the 30–110 Hz band, within 5 cents.
    - Mids and stabs: the strongest harmonic peak (harmonics 2–8), within 20 cents. Unison and wobble smear that peak:
      the released Mid / Stab rows read 4–19 cents. So for mids this guards against a wrong note; it is not a tuning
      measurement.
  - Subs and sustained sounds:
    - sub beating under 3 dB;
    - the held note loses no more than 6 dB.
- **Profile against the references.** This uses `tools/bass_profile.py`: third-octave bands, side per region, centroid
  above 120 Hz, flatness from 300 Hz to 3 kHz, and movement.
  - Liquid references: HPDG `quality-lab/liquid-2026-11/liquid_reference_profile.json`. These are 22 records, separated
    with HTDemucs; see HPDG `docs/audit/DNB_LIQUID_PASSPORT.md`.
  - Dancefloor references: `dancefloor_reference_profile.json`, 8 records.
- **Level.** Each preset is set to the median RMS of its group's bank presets on the same phrase, with peaks under
  −1 dBFS. The groups are:
  - Liquid: the Dancefloor subs and the four fitted Liquid presets.
  - Dancefloor: the released subs, the released mids and the released stabs, each a group of its own.

## What the references asked for

| | Liquid (22 records) | Dancefloor (8 records) |
|---|---:|---:|
| centroid above 120 Hz | 173 Hz | 405 Hz |
| flatness (0 tonal .. 1 noise) | 0.05 | 0.45 |
| side − mid (< 120 / –500 / –2k / > 2k Hz) | −39 / −28 / −15 / −6 | −41 / −19 / −8 / −6 |
| movement | 6.0 dB at 1.6 Hz | 7.3 dB at 3.2 Hz |

- **Liquid** is electronic but clean and dark. Its energy sits at 100–250 Hz and falls steeply above 300 Hz.
  - The first renders of L09–L15 were 8–19 dB too loud from 300 Hz to 1.6 kHz, relative to their total level. They
    were darkened: lower cutoffs, mono up to 220–250 Hz, oscillators an octave lower.
  - Caveat: a stem separator may send part of a bass's highs to "other", so the references may read darker than the
    records.
- **Dancefloor** is driven and wide.

## Liquid (L01–L08 unchanged; L09–L16 new)

All L09–L16 use the Advanced engine with an independent mono sine sub under the mids.

| ID | Name | Idea | centroid | flat | side | move dB@Hz | dist |
|---|---|---|---:|---:|---|---|---:|
| L09 | Glass Reese | 5 saws and a quiet saw an octave up, LP24 850 Hz, chorus, tape | 264 | .002 | −60/−18/−12/−8 | 2.6@0.5 | 19.8 |
| L10 | FM Velvet | sine an octave up, phase-modulated by a sine a fifth over; the index falls with the mod envelope | 215 | .000 | mono | 2.3@0.5 | 34.2 |
| L11 | Vowel Drift | Vowel wavetable, its position on a free whole-bar LFO | 321 | .006 | −60/−19/−15/−15 | 3.9@1.2 | 20.9 |
| L12 | Hollow Square | detuned square, LP12 450 Hz opening 0.7 octave on each note | 238 | .004 | −60/−26/−21/−21 | 2.2@0.5 | 17.6 |
| L13 | Rolling Pluck | 3 saws, a filter snap of 2.2 octaves / 180 ms, over a held sub | 209 | .002 | −60/−22/−19/−18 | 3.5@0.5 | 18.1 |
| L14 | Deep Wobble | 3 saws, resonant LP24 420 Hz on a 1/4 sine | 234 | .001 | −60/−24/−21/−22 | 4.6@2.2 | 20.3 |
| L15 | Sync Glow | Hard Sync wavetable swept by the mod envelope | 259 | .005 | −60/−22/−16/−16 | 3.0@0.5 | 19.1 |
| L16 | Organ Sub | sines on the octave and the twelfth, tape | 144 | .008 | mono | 5.3@0.5 | 34.5 |

- **Distance.** The mono presets (L01, L02, L04–L06, L08, L10, L16) score 34–46 against the references. Most of that is
  the side term, because the references are a little wide over 500 Hz. The wide presets score 18–21. The four fitted
  Liquid presets of the bank score 16–21, and the Dancefloor subs 34–46.
- **Levels.** All sit at −12.8 dBFS RMS on the phrase, with peaks −2.5 to −6 dBFS.
- **Checks.** Pitch is within 0.4 cents, sub beating is at most 0.6 dB, and the held note loses at most 1.8 dB
  (L06 / L08 decay by design).

## Dancefloor (new; the released rows unchanged)

| ID | Name | Lane / family | Idea | centroid | flat | dist |
|---|---|---|---|---:|---:|---:|
| D01 | Sub Punch | Sub808 | sine with a 3-semitone pitch drop over 14 ms | 175 | .002 | 61.4 |
| D02 | Sub Drive | Sub808 | sub warmth .15, exact 3rd / 5th harmonics .25 / .06 | 156 | .001 | 52.8 |
| D03 | Mid Reese Dark | A / reese | 7 saws and a saw an octave down, LP24 1.8 kHz, tube, multiband | 357 | .182 | 22.7 |
| D04 | Mid Growl | A / wobble | Growl wavetable on a 1/8 triangle, iron drive | 225 | .028 | 25.5 |
| D05 | Mid FM Neuro | A / reese | saw phase-modulated by a sine a fifth up, the index on a 1/16 square | 480 | .486 | 22.4 |
| D06 | Mid Wobble Fast | A / wobble | saws and a square an octave up, resonant LP24 on a 1/8 sine | 474 | .419 | 22.3 |
| D07 | Mid Acid Squelch | A / acid | one saw, resonance .75, filter envelope 3.4 octaves / 95 ms | 314 | .006 | 40.4 |
| D08 | Mid Fold | A / kickpulse | Fold wavetable swept by the mod envelope, wide | 307 | .052 | 25.8 |
| D09 | Stab Hoover | B / saw | 7 wide saws and a saw an octave down, a short pitch scoop | 361 | .117 | 25.6 |
| D10 | Stab Vowel | B / square | Vowel wavetable thrown by the filter envelope | 679 | .130 | 30.7 |
| D11 | Stab Sync | B / short | Hard Sync wavetable swept down, a saw under it | 591 | .133 | 30.8 |

The released Dancefloor rows score as follows on the same phrase:

| Released rows | dist |
|---|---:|
| Sub Clean / Warm / Heavy / Harmonic | 55–64 |
| Mid Reese / Wide / Wobble / Pulse | 23–27 |
| Mid Acid | 41.5 |
| Stabs | 25–26 |

The reference profile is the whole bass stem, sub and mids together, so a single sub or mid can only match it in part.

Families:

| Family | Presets |
|---|---|
| reese | Mid Reese, Mid Reese Dark, Mid FM Neuro |
| wide | Mid Wide Reese |
| wobble | Mid Wobble, Mid Wobble Fast, Mid Growl |
| kickpulse | Mid Pulse, Mid Fold |
| acid | Mid Acid, Mid Acid Squelch |
| saw | Stab Saw, Stab Hoover |
| short | Stab Short, Stab Sync |
| square | Stab Square, Stab Vowel |
| pulse | Stab Roll Pulse |

The generator seldom picks the acid family: no acid sound came up in 60 seeds. Its two presets can be reached with
the lane's < > keys.

## Known

- **HPDG `Bass808Lab` fails.** Its check "presets through the master" requires a single note to peak over −14 dBFS.
  - The released Mid Reese, Mid Wide Reese, Mid Acid and Stab Saw have failed it since round 6–7 (2026-11-27).
  - The new mids and stabs were levelled to the released ones, so they fail it as well: their note peaks are −9.6 to
    −18 dBFS.
  - Either the Dancefloor mid and stab level or the check has to change. That is the owner's call.
- **Listening.** None yet.
  - Renders: `build/checks/dnb-presets/<style>/final`.
  - HPDG loops: `HPDG/build/checks/dnb-bass-loops`.
  - The plugin: `build/dancefloor/HPDG808_artefacts/Release/VST3/HPDG 808.vst3` (not installed).
- **Not run.** 44.1 / 96 kHz, other block sizes and the MIDI sweep. The L07 / L11 free-LFO phase across notes was not
  inspected.

## Jump-Up pilot: JU-S01, A01, A02, A05, B01, B02 (2026-12-01, branch research/jump-up)

The recipes are the maintainer's brief (`tools/jumpup_recipes.json`, schema `hpdg.jumpup.research-recipes.v1`: typed
BassSettings proposals, not importable states). `dnb_presets.py --style jumpup [--ids JU-S01,... | all]` converts each
field into the bank's keys from a clean explicit Advanced state (`jumpup_row`: every oscillator, envelope, LFO, mod
slot and master field written; PM From -1 -> 0 "None", 1 -> OSC B, 2 -> OSC C), renders it, measures it, levels it and
appends the row. Pilot first (the brief, section 13); the other 12 recipes wait for listening.

- **Phrases**, 174 BPM, F minor. Sub: F1 / Ab1 / Eb1 with re-attacks, F1 held a bar. Mids / stabs (MIDI = sub + 12):
  16th, 8th, dotted 8th and quarter gates (the hook's), F2 held two beats for the pitch check.
- **Level**: the released Dancefloor subs / mids / stabs, each group rendered on the Jump-Up phrase of its kind.
- **HPDG**: Mid Bass A plays Donk / Vowel Talk / Foghorn (`ju_donk` / `ju_talk` / `ju_foghorn`), Mid Bass B Laser /
  Metallic (`ju_laser` / `ju_metallic`); Sub Pure joins the Jump-Up Sub808 rotation (the Mid / Stab rows are kept out
  of it).

| ID | Name | Kind | gain dB | rms | peak | mid_db | f0 c | centroid | flat | side (<120 / -500 / -2k / >2k) | verdict |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---|---|
| S01 | Sub Pure | sub | -5.9 | -12.7 | -5.3 | -32.9 | 0.6 | 158 | .022 | mono | ok |
| A01 | Mid PM Donk | mid | +1.9 | -29.7 | -13.3 | 5.9 | 0.0 | 320 | .009 | mono | ok |
| A02 | Mid Vowel Talk | mid | +8.0 | -31.7 | -9.0 | 11.2 | 3.0 | 1217 | .348 | mono | ok |
| A05 | Mid Foghorn | mid | -4.5 | -29.6 | -14.3 | 7.6 | 7.2 | 263 | .010 | -40 / -20 / -17 / -18 | ok |
| B01 | Stab Laser | stab | +2.3 | -32.2 | -10.7 | 39.3 | 0.0 | 400 | .159 | mono | ok |
| B02 | Stab Metallic | stab | -0.1 | -32.1 | -12.3 | 33.9 | 1.2 | 495 | .027 | mono | ok |

Group targets: sub -12.76, mid -29.65, stab -32.13 dBFS RMS. A02 lands 2 dB under its target: its drive and filter
LFO make the gain-to-RMS step non-linear; a second level pass or the ear decides.

- **Checks passed**: no NaN, no clipped sample, DC, peak under -1 dBFS, pitch (sub 0.6 c; mids / stabs <= 7.2 c by the
  harmonic-peak guard), sub beating 1.2 dB and the held sub note -0.04 dB.
- **Not run**: the brief's DSP matrix (44.1 / 96 kHz, 64-1024 buffers, gates 1/64-1 bar at 170 / 174 / 176 BPM,
  velocity 50 / 90 / 127), PM alias against a high-rate reference, true peak, simultaneous Trio. No reference profile
  distance: the Jump-Up records' mids sit partly in the "other" stem (HPDG `DNB_JUMP_UP_PASSPORT.md`).
- **Listening**: none yet. Renders: `build/checks/dnb-presets/jumpup/final`.
