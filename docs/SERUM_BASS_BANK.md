# Presets made from the maintainer's bass folder, and Trap without recordings (2026-12-20)

Maintainer: "remove the WAV samples from Trap altogether, we use only our HPDG808 ... the presets in D:\bass go into our
HPDG808 and then into HPDG; each one to the substyle it fits; every preset must sound and must not spoil the substyle's
generation."

## How they are made

- Serum 1 presets were rendered on F1 (43.65 Hz) and are the reference. No recording is in the plugin.
- `Factory/Trap/TRnn`, `Factory/DnB/DNnn` and `Factory/Techno/TC29+`: OSC A plays a drawn wave, 24 or 64 single cycles over
  2.4 s taken from the reference's harmonics, crossfaded; after that the last cycle holds while the note is held. A short
  search (differential evolution, the plugin's own render against the reference) sets the rest: cutoff, drive, unison,
  chorus, width, noise and, for an 808, the pitch drop (Mod Env to Pitch). 808s have one voice and are mono.
- Level: the K-weighted level of the substyle's own bank on the same phrase (Jump-Up: of the preset of the same family),
  at most 1 dB over its RMS, peaks under -1 dBFS. Sounds brighter than their group get a lower cutoff.
- Mids and stabs have no sub of their own: the Sub808 lane plays it (low cut 95-180 Hz, mono below 140-300 Hz).

## Where they went

`fit` is the search's distance to the original (0 = the same; under about 6 very close, over 10 the same character but not
the same movement). `hi` is the energy over 1.5 kHz against the whole sound, dB, after the cutoff that fits it to the group.

### Neurofunk, Mid Bass A

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Mid Arc Growl | ArcSamples_Neuro_Bass_01 | nf_growl | 7.7 | -15.3 | -4.3 | -8 |
| Mid Roar | dnb_roar_bass | nf_growl | 12.6 | -14.9 | -1.8 | -8 |
| Mid Flanged Reese | BASS_FLANGE | nf_reese | 14.3 | -16.9 | -2.7 | -8 |
| Mid Rolling Neuro | Neuro | nf_reese | 7.2 | -16.2 | -2.7 | -26 |
| Mid Deep Neuro | NeuroBass | nf_reese | 9.6 | -14.3 | -2.1 | -19 |
| Mid Snarl Reese | SneuroBass | nf_reese | 9.6 | -15.0 | -3.0 | -9 |
| Mid Frog Throat | BS_FROGMODE | nf_formant | 10.5 | -16.8 | -1.2 | -8 |
| Mid Torn Metal | V3G_bass_012 | nf_pm | 10.2 | -16.4 | -2.7 | -8 |
| Mid Monkey FM | Monkey | nf_pm | 9.9 | -15.1 | -4.1 | -8 |
| Mid Drumstep FM | dnbdrumstep_Jno1 | nf_pm | 10.9 | -17.2 | -3.6 | -8 |
| Mid Rusty Engine | V3G_bass_029 | nf_pm | 7.8 | -15.1 | -3.2 | -8 |

### Jump-Up, Mid Bass A

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Mid High Foghorn | BASS_High_Foghorn | ju_foghorn | 9.8 | -17.4 | -7.5 | -5 |
| Mid Deep Horn | Deep_Horn_Bass | ju_foghorn | 9.1 | -13.5 | -1.2 | -34 |
| Mid Plate Horn | Horn_plates | ju_foghorn | 8.6 | -13.3 | -1.2 | -17 |
| Mid Chatter | JUMP_UP_BASS | ju_talk | 10.1 | -23.2 | -12.0 | -8 |
| Mid Fat Formant | KT_Fat_Formant | ju_talk | 8.7 | -23.3 | -13.7 | -8 |
| Mid Jumpy Donk | Jumpy2 | ju_donk | 8.6 | -18.3 | -4.1 | -9 |
| Mid Mars Wobble | Wobbler_Mars | ju_pwobble | 8.8 | -16.7 | -4.2 | -10 |
| Mid Spooky Wub | Spooky | ju_wub | 9.3 | -15.8 | -4.2 | -10 |
| Mid Stomper | BASS_STOMPER | ju_womp | 11.5 | -17.6 | -4.8 | -16 |

### Jump-Up, Mid Bass B

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Stab Siren | V3G_bass_008_siren | ju_laser | 7.9 | -23.7 | -8.5 | -6 |

### Dancefloor, Mid Bass A

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Mid Festival Reese | Dimension_Type_Bass | reese | 5.5 | -28.6 | -17.4 | -10 |
| Mid Festival Wobble | Dimension_Type_Bass_2 | wobble | 9.1 | -28.6 | -14.2 | -9 |
| Mid Rolling Wobble | ROLL_DAT_BASS | wobble | 8.5 | -28.5 | -16.1 | -9 |
| Mid Torn Wobble | V3G_bass_015 | wobble | 9.5 | -28.5 | -16.1 | -9 |
| Mid Dialled Pulse | BS_Dial_it_in | kickpulse | 11.9 | -28.0 | -19.4 | -28 |

### Dancefloor, Mid Bass B

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Stab Bright Short | Dancefloor_DNB_Bass | short | 7.5 | -31.2 | -15.5 | -17 |
| Stab Main Hit | Dancefloor_Mid_Bass | short | 8.7 | -31.6 | -13.0 | -10 |
| Stab Boombastic Saw | Drum_N_Boombastic_Alliask | saw | 11.0 | -31.9 | -17.0 | -8 |

### Dancefloor, Sub808

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Sub Deep Anchor | Dancefloor_Sub |  | 4.0 | -12.4 | -6.4 | -62 |

### Liquid, Sub808

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Tech Roller | Bass_LiquiTech |  | 6.1 | -13.1 | -5.9 | -34 |
| Sugar Reese | T_Sugah_bass |  | 6.8 | -14.8 | -5.3 | -35 |
| Graceful Round | b_grace |  | 6.6 | -13.0 | -5.4 | -34 |
| Soft Night | baldezh_osc_A |  | 5.2 | -14.8 | -3.9 | -34 |
| Simple Warmth | dnb_bass |  | 4.9 | -12.9 | -6.5 | -38 |

### Techno Driving, Sub808

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Floor Mover | BS_Floor_Mover_1 |  | 10.3 | -12.5 | -2.2 | -40 |
| Greedy Roll | BS_Greed_1 |  | 8.0 | -11.7 | -4.6 | -40 |
| Block Bass | bass_blocus |  | 6.9 | -11.4 | -4.0 | -40 |
| Donkey Kick | donkey |  | 10.6 | -11.9 | -2.5 | -40 |

### Dark Trap, Sub808

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Karate Chop | the old DT01 |  | 4.1 | -14.5 | -7.0 | -57 |
| Day Prayer | the old DT02 |  | 6.0 | -14.3 | -4.3 | -43 |
| Night Boom | the old DT03 |  | 6.7 | -14.3 | -5.5 | -47 |
| Spun Knock | the old DT04 |  | 3.9 | -14.3 | -4.6 | -55 |
| Night Boom 2 | the old DT05 |  | 4.8 | -15.4 | -5.8 | -42 |
| Spun Sub | the old DT06 |  | 5.9 | -14.5 | -4.5 | -49 |
| Spun Distort | the old DT07 |  | 3.8 | -14.4 | -6.3 | -47 |
| Rust Distort | the old DT08 |  | 3.4 | -14.4 | -6.4 | -42 |
| Rack Distort | the old DT09 |  | 5.1 | -14.4 | -5.0 | -45 |
| Subway Low | the old DT10 |  | 9.4 | -14.2 | -7.9 | -50 |
| Mad High | the old DT11 |  | 4.7 | -15.1 | -8.3 | -52 |
| Subway Low 2 | the old DT12 |  | 4.4 | -14.1 | -5.1 | -58 |
| Tag Boom | the old DT13 |  | 5.3 | -14.4 | -3.2 | -40 |
| Dirty Sub | BS_Dirty_808_1 |  | 6.7 | -13.9 | -6.7 | -63 |
| Ringing Stone | 808_-_Zeolite |  | 4.3 | -14.0 | -5.2 | -60 |
| Heavy Fusion | GOGETA_808 |  | 2.4 | -13.7 | -5.5 | -46 |
| Cold Hold | KZ_BS_Trap_8O8 |  | 6.2 | -14.0 | -6.1 | -53 |
| Deep Vault | FAT_808 |  | 11.6 | -14.0 | -8.3 | -62 |

### ATL Classic, Sub808

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Purple Drop | 808_-_Smoke_Purpp |  | 5.5 | -13.5 | -2.9 | -53 |
| Low Rumble | 808_-_Da_Rumbla |  | 5.4 | -12.8 | -3.1 | -56 |
| Straight Line | 808_-_Linear |  | 2.3 | -12.5 | -4.0 | -57 |
| Hard Chop | 808_-_The_More_You_Know |  | 5.3 | -13.1 | -3.8 | -52 |
| Squeak Knock | 808_-_Squek |  | 4.6 | -12.5 | -2.5 | -50 |
| Short Round | BS_19_808 |  | 8.1 | -12.6 | -6.1 | -61 |
| Jersey Roll | Bass_808_Jersey |  | 4.5 | -13.1 | -4.4 | -53 |
| Crown Long | 808_-_Real_King |  | 4.1 | -12.8 | -5.6 | -51 |

### Memphis Trap, Sub808

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Tape Square | 808_-_Done |  | 3.2 | -13.3 | -1.3 | -49 |
| Straight Dirt | 808_-_Straight_Up |  | 5.5 | -12.5 | -3.2 | -51 |
| Quick Thump | 808_-_Short_Magic |  | 3.2 | -10.9 | -1.7 | -53 |

### Luxury Trap, Sub808

| Preset | From | Family | fit | rms | peak | hi |
|---|---|---|---:|---:|---:|---:|
| Clean Long | 808_-_Fatal_Clean |  | 8.4 | -12.5 | -2.9 | -55 |
| Velvet Hold | 808_Wicked |  | 5.8 | -12.6 | -4.5 | -54 |
| Warm Second | 808_-_This_TOo |  | 7.4 | -13.2 | -4.2 | -56 |

## Not taken

| Preset | Why |
|---|---|
| 808 Kirei | the second and third harmonics are 9-11 dB over the fundamental: no 808 low end |
| 808 - Fancies | peaky and thin: 6 dB under the Memphis set at full level |
| Deep Tings | the pitch slides down through the whole note: out of key on any line |
| Generic Jump Up, LUN JumpUP | inharmonic FM with no stable note |
| ANGRY BASS, Jump Down, remnant, bass 001, bass 002 | full-range basses: the energy is in the sub, with dirt over it. In DnB the Sub808 lane is a clean sub and the mids have none, so neither lane fits them |
| Backloop | an inharmonic bell-like FM under the note (partials at 49, 142, 234 Hz) |
| DSG Crank | a short wide pluck: 7 dB quieter than the Liquid bank, 20 from its original |
| V3G bass 025 | its wobble did not survive (fit 18.8) and it was close to Torn Wobble |
| BOSS FIGHT, most Serum 2 techno presets | Acid / Hypnotic / Peak Time sounds; those styles are hidden in HPDG |
| Serum 2: 808 TRAPHIPHOP, The Lost 808, AGY Dark Pulse Sub, Akayo 16ths Pluck | no render to fit to; converting by parameters loses the wavetables, warp, effects and most modulation |

A Serum 2 preset can still be fitted from one exported WAV: F1, held 2.5 s, no reverb.

## Trap without recordings

- The 34 WAV 808s left HPDG's `Samples/Trap/Sub808`; DT01-DT13 (a recording's attack in the Sample layer) were replaced
  under the same names by `TR01`-`TR13`, at the level Dark Trap had.
- No Trap preset holds a sample. Check: HPDG `HPDG_GenerationQualityLab --trap-808-check`.
- Boom Bap keeps its own samples: they are the maintainer's.
