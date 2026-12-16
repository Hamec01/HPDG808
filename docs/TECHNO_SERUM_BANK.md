# Techno bass bank from Serum presets — 2026-12-11

Owner (2026-12-11): rebuild the HPDG 808 Techno presets completely, from the Serum presets we have.
The 28 released Techno program slots (161-188 in `BassFactoryPresets.inc`) keep their numbers and now load
`Source/Bass808/Factory/Techno/TC01..TC28.hpbass` (factory patch ids 201-228). The 28 old fitted presets moved to
`BassRetiredPresets.inc` (recognised in saved projects, not in the browser or the Sub808 rotation). HPDG picks them by
substyle prefix (Driving (named Peak Time until 2026-12-16) / Hypnotic / Minimal / Detroit / Dub / Acid / Hard), 4 each.

## How they are made (`tools/techno_serum_bank.py`)

`tools/serum_to_hpdg808.py` (from `codex/hpdg808-serum-import`, unchanged) converts the Serum 1 patch; on top:
- **real wavetable frame** instead of the converter's saw: Serum factory tables from `Documents/Xfer/Serum Presets/Tables`,
  user tables from the .fxp itself (a second zlib stream of 2048-sample frames after the parameter block); the frame at
  the oscillator's WT position, FFT-resampled to the 512-point Draw Wave on Advanced OSC A (`advDrawA`); OSC A/B swap
  when only B has a table;
- **cutoff envelope**: Serum matrix routes Env 1-3 -> Filter 1 cutoff (parameter 45) become Filter A `advEnvA`
  (amount x 11.43 oct, the cutoff knob's 8 Hz-22 kHz span, clamped to +-6) with that envelope's ADSR on `advFenv`;
  this is what opens the acid / techno basses (the plain conversion left most of them closed: Acid 001 at -35 dB);
- Serum Distortion -> voice FX Drive (Classic 8 dB, mix 0.6), mono below 120 Hz, limiter on;
- level: every patch at -14.0 dB RMS (+-0.5) on the techno test line (128 BPM, A1: offbeat 8ths, a 16th roll, a long
  note), peaks -0.2 .. -8.4 dBFS; gain above +6 dB goes to FX Output.

Not carried over (in each patch's notes): LFO / macro routes, Serum FX other than distortion, noise oscillator, warp,
custom envelope curves, a second wavetable (played as saw).

## The bank

| Slot | Name | Source | Wavetable | Filter env | RMS / peak dB | sub / mid share |
|---|---|---|---|---|---|---|
| TC01 | Driving - Dirty Saw Drive | Sample Magic Deep & Dub Techno: `sm_ddt_bass_techno_bass_4` | DirtySaw.wav fr 3 | +6.00 oct | -13.95 / -0.24 | 0.082 / 0.469 |
| TC02 | Driving - FM Punch | Serum factory Bass: `BA Tech Step FM [SD]` | basic shapes | — | -13.93 / -0.96 | 0.441 / 0.177 |
| TC03 | Driving - Poly Stack | Sample Magic Deep & Dub Techno: `sm_ddt_bass_chicago_deep_3` | CFC_squ_0001.wav fr 80 | — | -14.03 / -4.83 | 0.310 / 0.301 |
| TC04 | Driving - Square Stomp | Sample Magic Deep & Dub Techno: `sm_ddt_bass_stompy` | PerfectSQSteps.wav fr 0 | +6.00 oct | -13.99 / -5.58 | 0.533 / 0.124 |
| TC05 | Hypnotic - FM Roll | Sample Magic Deep & Dub Techno: `sm_ddt_bass_techno_bass_1` | FMFM.wav fr 16 | +6.00 oct | -14.02 / -3.05 | 0.504 / 0.129 |
| TC06 | Hypnotic - Warm Pulse | Sample Magic Deep & Dub Techno: `sm_ddt_bass_techno_bass_3` | Basic_Wrd.wav fr 4 | +6.00 oct | -14.05 / -7.80 | 0.466 / 0.181 |
| TC07 | Hypnotic - Moving Reese | Sample Magic Deep & Dub Techno: `sm_ddt_bass_moving_around` | Reesey Mess 3 [SL].wav fr 2 | — | -13.99 / -3.33 | 0.282 / 0.370 |
| TC08 | Hypnotic - Creamy Juno | Sample Magic Deep & Dub Techno: `sm_ddt_bass_fat_and_creamy` | Jno.wav fr 5 | — | -14.02 / -4.61 | 0.367 / 0.229 |
| TC09 | Minimal - Short Sub | PML Overdrive Techno: `PML_TPK_Bass_003` | basic shapes | — | -13.95 / -4.83 | 0.750 / 0.082 |
| TC10 | Minimal - Donk | Sample Magic Deep & Dub Techno: `sm_ddt_bass_donky` | Misfits.wav fr 0 | +6.00 oct | -14.08 / -3.45 | 0.600 / 0.112 |
| TC11 | Minimal - Wavetable Donk | Sample Magic Deep & Dub Techno: `sm_ddt_bass_wavetable_donk` | basic shapes | — | -14.01 / -2.58 | 0.383 / 0.226 |
| TC12 | Minimal - Deep Wobble | Sample Magic Deep & Dub Techno: `sm_ddt_bass_deep_whobble` | basic shapes | — | -13.99 / -0.71 | 0.608 / 0.139 |
| TC13 | Detroit - Chicago Deep | Sample Magic Deep & Dub Techno: `sm_ddt_bass_chicago_deep_1` | basic shapes | — | -14.11 / -3.73 | 0.400 / 0.223 |
| TC14 | Detroit - Chicago Wave | Sample Magic Deep & Dub Techno: `sm_ddt_bass_chicago_deep_2` | CFC - wave21.wav fr 7 | — | -14.03 / -2.21 | 0.528 / 0.133 |
| TC15 | Detroit - Vintage | Sample Magic Deep & Dub Techno: `sm_ddt_bass_vintage` | basic shapes | +6.00 oct | -14.02 / -1.45 | 0.239 / 0.319 |
| TC16 | Detroit - Juno PWM | PML Overdrive Techno: `PML_TPK_Bass_001` | PWM Juno.wav fr 111 | +5.91 oct | -14.04 / -7.04 | 0.808 / 0.046 |
| TC17 | Dub - Wet Low | Sample Magic Deep & Dub Techno: `sm_ddt_bass_wet_and_low` | Kream.wav fr 7 | +6.00 oct | -14.00 / -4.36 | 0.479 / 0.193 |
| TC18 | Dub - Reso Fifth | Sample Magic Deep & Dub Techno: `sm_ddt_bass_wet_reso` | MiniBass.wav fr 2 | +6.00 oct | -14.01 / -3.18 | 0.064 / 0.429 |
| TC19 | Dub - Floppy | Sample Magic Deep & Dub Techno: `sm_ddt_bass_floppy_bass` | basic shapes | — | -14.10 / -2.27 | 0.222 / 0.375 |
| TC20 | Dub - Deep PWM | PML Overdrive Techno: `PML_TPK_Bass_002` | PWM MG.wav fr 16 | +4.61 oct | -14.19 / -0.76 | 0.567 / 0.122 |
| TC21 | Acid - Classic Line | PML Overdrive Techno: `PML_TPK_Acid_001` | Acid.wav fr 8 | +6.00 oct | -14.08 / -0.97 | 0.143 / 0.515 |
| TC22 | Acid - Squelch | PML Overdrive Techno: `PML_TPK_Acid_002` | basic shapes | +3.22 oct | -13.99 / -2.55 | 0.605 / 0.076 |
| TC23 | Acid - Round Acid | PML Overdrive Techno: `PML_TPK_Acid_003` | Acid.wav fr 0 | +6.00 oct | -14.51 / -0.57 | 0.235 / 0.286 |
| TC24 | Acid - Animal Squelch | Sample Magic Deep & Dub Techno: `sm_ddt_bass_techno_bass_2` | FFT_Animal 1.wav fr 3 | +6.00 oct | -14.03 / -5.35 | 0.140 / 0.328 |
| TC25 | Hard - Sludge | Serum factory Bass: `BA Sludgecrank [SN]` | SubBass_1.wav fr 0 | — | -14.00 / -8.15 | 0.519 / 0.112 |
| TC26 | Hard - Drill Drive | Serum factory Bass: `BA Drill [CFA]` | basic shapes | — | -13.96 / -1.93 | 0.543 / 0.112 |
| TC27 | Hard - Kream Grind | Serum factory Bass: `BA Complextro 2 [CFA]` | Kream.wav fr 32 | — | -14.00 / -8.35 | 0.553 / 0.101 |
| TC28 | Hard - Crushed | Serum factory Bass: `BA Downsampler [FN]` | basic shapes | — | -13.94 / -1.56 | 0.535 / 0.120 |

## Rebuild

```powershell
python -I tools/techno_serum_bank.py convert <out> <folders with the source .fxp>
python -I tools/techno_serum_bank.py render <out> build/techno-lab/Release/HPDG_Bass808Snapshot.exe 128
python -I tools/techno_serum_bank.py install <bank.json> .
```
`tools/techno_serum_bank.json` lists slot, name, source preset and saved gain.

## Checks (2026-12-11, build/techno-lab)

- ctest: PresetBrowser, DrawWave, SynthTimeline, AutoGrid, OscB, Memphis, Wavetable, OwnerEngine, OwnerFactory,
  ClassicGolden pass. ClassicGolden: 0 changed; the 84 renders of the retired Techno presets removed from
  `Tests/golden/classic_v1.tsv`. PresetBrowser's category check now uses "Synth Bass": the only "Reese" factory preset was
  the retired "Hard - Bright Dirty". Trio fails as before this change (Neurofunk mid count, unrelated).
- Mirrored into HPDG (`Source/Bass808`, `Factory/Techno`, CMake glob).
- No listening renders for the owner: the owner listens in the plugin built from HUB.

Rights: the Draw Wave frames are single cycles taken from Xfer's factory tables and from tables embedded in the
Sample Magic / PML preset packs; the patches are derived from those packs' presets. Confirm the packs' licences allow
shipping derived patches inside HPDG / HPDG 808 before a public release.
