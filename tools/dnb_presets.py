"""DnB bass presets (Liquid L01-L16, Dancefloor D01-D11): recipes, render, measure, level, write.

The canonical source of these rows of Source/Bass808/BassFactoryPresetsLater.inc: change a recipe here and run the
script again. --write replaces this script's rows in place (every "Liquid - " row of the file for --style liquid; the
D-recipes' own names for --style dancefloor) and appends them at the end; no other row is touched (the bank's fitted
presets and the released Dancefloor rows stay as they are).

usage: python -I tools/dnb_presets.py <HPDG_Bass808Snapshot.exe> <work folder> --style liquid|dancefloor [--write]
       [--refs <reference profile json>]   (HPDG quality-lab/<style>/..._reference_profile.json, tools/bass_profile.py)

Each recipe is rendered through the whole plugin path (--adv-render, 48 kHz, 256-sample blocks) on its style's phrase
and measured:
  rms / peak         of the whole phrase (dBFS)
  f0 cents           every held note: zero crossings of the 30-110 Hz band, filtered whole (subs; against the note and
                     its octaves), or the strongest harmonic 2-8 peak of the note's spectrum (mids / stabs: low-cut unison
                     saws: a guard, the released rows read 4-19); fail > 5 / 20 cents
  beat_db, hold_db   the held last note's sub band: spread around its trend (fail > 3 dB) and end vs start (sustained
                     sounds: fail < -6 dB); subs and Liquid only
  mid_db             100 Hz-1 kHz vs < 100 Hz energy
  profile            tools/bass_profile.py: centroid (Hz, mid above 120 Hz), flatness 300 Hz-3 kHz (0 tonal .. 1 noise),
                     side - mid per region (< 120, 120-500, 500-2k, > 2k Hz), movement depth (dB) and rate; with --refs
                     the distance to the references' mean profile and its parts
  dc                 the mean over the held note's steady part, a whole number of its periods (fail > 1e-3)
  nan, clip
Levels: every preset to the median RMS of its group's bank presets as the bank plays them on the same phrase (Liquid:
the Dancefloor subs and the four fitted Liquid presets; Dancefloor: the released subs / mids / stabs of its group),
peaks under -1 dBFS.
"""
import json
import os
import subprocess
import sys

import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfiltfilt

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bass_profile as BP  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LATER = os.path.join(ROOT, 'Source', 'Bass808', 'BassFactoryPresetsLater.inc')
BANK = os.path.join(ROOT, 'Source', 'Bass808', 'BassFactoryPresets.inc')

# ---------------------------------------------------------------------------------------------------- phrases
# Liquid, 172 BPM: A minor i - VI - III - VII (A1 F1 C2 G1), re-attacks on the 2-step, G1 held a whole bar
PHRASE = '33:0:2.5 33:2.5:1.5 29:4:3.75 36:8:2.5 36:10.5:1.5 31:12:4'
LEGATO_PHRASE = '33:0:4.1 29:4:4.1 36:8:4.1 31:12:4'   # overlapping notes: the Legato mode's own line
# Dancefloor, 174 BPM: F minor in the C#1-F1 register (the round 6 sub register), a rolling 8th / 16th drop line,
# C#1 held a whole bar
DF_PHRASE = '29:0:0.75 29:0.75:0.5 32:1.5:1 29:2.5:1.5 27:4:1.5 27:5.5:0.5 29:6:2 25:8:3.5 29:11.5:0.5 25:12:4'
STYLE = {
    'liquid': dict(bpm=172.0, held=(31, 12.0, 4.0), prefix='Liquid - '),
    'dancefloor': dict(bpm=174.0, held=(25, 12.0, 4.0), prefix='Dancefloor - '),
    'jumpup': dict(bpm=174.0, held=(29, 12.0, 4.0), prefix='Jump-Up - '),
}

# ---------------------------------------------------------------------------------------------------- bases
# Classic: every field written (a missing one would take BassSettings' defaults: the Trap 808's 18 st punch, drive 4.5,
# saturation 0.8, Glide), so nothing of another genre leaks in.
_CLASSIC = {
    'advEngine': 0, 'oscADraw': 0, 'sampleLevelDb': -60, 'synthLevelDb': 0, 'wave': 0, 'shape': 0, 'sub': 0, 'subOctave': 1,
    'punchSemitones': 0, 'punchMs': 4, 'drive': 1, 'bias': 0, 'saturation': 0, 'toneHz': 16000, 'toneFallOct': 0,
    'clickDb': -60, 'boostDb': 0, 'oscBLevel': -60, 'oscBShape': 0, 'oscBDecay': 180, 'oscBSustain': 0,
    'attackMs': 4, 'swellDb': 0, 'swellMs': 20, 'holdSeconds': 0, 'decaySeconds': 0.8, 'sustain': 0.95, 'releaseMs': 40,
    'filterType': 0, 'cutoffHz': 20000, 'resonance': 0, 'filterEnvOct': 0, 'filterDecayMs': 200, 'filterKey': 0,
    'lfoRateHz': 1, 'lfoSync': 0, 'lfoDepth': 0, 'lfoRetrigger': 1,
    'satModel': 0, 'satDriveDb': 0, 'satHarmonics': 0.5, 'satEvenOdd': 0, 'satMix': 0, 'phantom': 0, 'busFilter': 0,
    'lowCutHz': 0, 'masterSub': 0, 'masterSubHz': 30, 'masterFreqHz': 120, 'masterLowGainDb': 0, 'masterWidth': 0,
    'masterHarmType': 0, 'masterHarmonics': 0, 'masterHarmSide': 0.5, 'masterDampenHz': 2000, 'masterThresholdDb': -12,
    'masterReleaseMs': 150, 'masterDynamics': 0, 'masterLimit': 0, 'mode': 0, 'glideMs': 40, 'tuneSemitones': 0,
    'velocity': 0.3,
}
# Advanced: the sub is its own mono sine at the note, the mids are low-cut and mono low, so the fundamental never beats
# against a detuned oscillator (the brief's "independent sine sub").
_ADV = {
    'advEngine': 1, 'mode': 0, 'glideMs': 40, 'tuneSemitones': 0, 'velocity': 0.3, 'busFilter': 0, 'masterLimit': 0,
    'advSubOn': 1, 'advSubWave': 0, 'advSubOct': 0, 'advSubLevel': -1, 'advSubWarm': 0, 'advSubH3': 0, 'advSubH5': 0,
    'advNoise': -60, 'advOscBOn': 0, 'advOscCOn': 0,
    'advFltAType': 1, 'advCutA': 20000, 'advResA': 0, 'advKeyA': 0, 'advEnvA': 0, 'advDrive': 0, 'advFltBOn': 0,
    'advAmpA': 4, 'advAmpD': 700, 'advAmpS': 0.92, 'advAmpR': 50,
    'advFenvA': 1, 'advFenvD': 250, 'advFenvS': 0, 'advFenvR': 120,
    'advFxDrvModel': 0, 'advFxDrv': 0, 'advFxDrvMix': 1, 'advMb': 0, 'advChoMix': 0, 'advWidth': 0, 'advMonoHz': 0,
    'advMidLevel': 0, 'lowCutHz': 0,
}
_SAWS = dict(_ADV, advOscAOn=1, advOscAWave=2, advOscAOct=0, advOscAUnison=3, advOscASpread=0.4, advOscAShape=0,
             advOscALevel=-6, lowCutHz=120, advMonoHz=160)
# Dancefloor mids / stabs: no sub (the Sub808 lane is the sub), low-cut, mono under 250-300 Hz, the master limiter on,
# as the released Mid / Stab rows
_MID = dict(_ADV, mode=1, advSubOn=0, masterLimit=1, advOscAOn=1, advOscAWave=2, advOscAOct=0, advOscAUnison=1,
            advOscALevel=-8, lowCutHz=150, advMonoHz=250, advWidth=1.0, advAmpA=2, advAmpD=400, advAmpS=1, advAmpR=60)
_STAB = dict(_MID, mode=0, advAmpA=1, advAmpD=300, advAmpS=0.3, advAmpR=90, advFenvA=1, advFenvS=0, advFenvR=120,
             lowCutHz=180, advMonoHz=300)

# ---------------------------------------------------------------------------------------------------- recipes
# (name, id, phrase, kind, settings); kind: sub (sustained sub), held (a sustained sound with a sub), short (may decay),
# mid / stab (Dancefloor's Mid Bass A / B: no sub of their own)
LIQUID = [
    ('Liquid - Pure Sub', 'L01', PHRASE, 'sub',
     dict(_CLASSIC, attackMs=4, decaySeconds=0.8, sustain=0.97, releaseMs=40)),
    ('Liquid - Warm Harmonic Sub', 'L02', PHRASE, 'sub',
     dict(_ADV, advSubWarm=0.15, advSubH3=0.08, advSubH5=0.01, advAmpA=4, advAmpD=600, advAmpS=0.9, advAmpR=50)),
    ('Liquid - Soft Reese', 'L03', PHRASE, 'held',
     dict(_SAWS, advOscADetune=0.16, advCutA=900, advResA=0.1, advKeyA=0.3, advFxDrvModel=2, advFxDrv=3, advFxDrvMix=0.3,
          advWidth=0.6, advMidLevel=0, advAmpA=6, advAmpD=750, advAmpS=0.9, advAmpR=55)),
    ('Liquid - Analog Round', 'L04', PHRASE, 'held',
     dict(_CLASSIC, wave=1, shape=0.12, sub=0.15, attackMs=5, decaySeconds=0.45, sustain=0.74, releaseMs=40,
          toneHz=900, filterType=0, cutoffHz=1000, resonance=0.1, drive=1.25, saturation=0.12,
          oscBLevel=-23, oscBShape=0.12, oscBDecay=180, oscBSustain=0.15)),
    ('Liquid - Melodic Legato', 'L05', LEGATO_PHRASE, 'held',
     dict(_CLASSIC, shape=0.08, attackMs=5, decaySeconds=0.7, sustain=0.88, releaseMs=35, toneHz=1800, cutoffHz=1800,
          resonance=0.04, drive=1.2, saturation=0.08, mode=1, glideMs=45)),
    ('Liquid - Soul Pluck', 'L06', PHRASE, 'short',
     dict(_CLASSIC, wave=1, shape=0.16, sub=0.15, attackMs=2, decaySeconds=0.18, sustain=0.38, releaseMs=25,
          toneHz=1800, cutoffHz=1400, resonance=0.12, filterEnvOct=1.2, filterDecayMs=100, punchSemitones=0.5, punchMs=4,
          drive=1.35, saturation=0.18, oscBLevel=-21, oscBShape=0.2, oscBDecay=100, oscBSustain=0.05)),
    ('Liquid - Atmospheric Pulse', 'L07', PHRASE, 'held',
     dict(_SAWS, advOscADetune=0.25, advCutA=800, advResA=0.12, advKeyA=0.3, advWidth=0.8, advMidLevel=-2,
          advChoMix=0.2, advChoRate=0.3, advChoDepth=0.4,
          advLfo1Shape=0, advLfo1Sync=2, advLfo1Retrig=0, advMod1Src=1, advMod1Dst=14, advMod1Amt=0.05,
          advAmpA=9, advAmpD=850, advAmpS=0.9, advAmpR=70)),
    ('Liquid - Electric Bass', 'L08', PHRASE, 'short',
     dict(_CLASSIC, shape=0.08, attackMs=3, decaySeconds=0.32, sustain=0.6, releaseMs=35, toneHz=2200, toneFallOct=0.6,
          cutoffHz=1900, resonance=0.08, drive=1.3, saturation=0.13, oscBLevel=-12, oscBShape=0.22, oscBDecay=110,
          oscBSustain=0.1)),
    # ---- round 2 (2026-11-30): electronic Liquid basses. The 22 reference records' bass stems: centroid 173 Hz (the
    # mid above 120 Hz), flatness 0.05 (tonal, little grit), mid 100 Hz-1 kHz -9.6 dB under the sub (L01-L08: -32 .. -15),
    # movement 6 dB at 0.5-2 Hz. So: brighter mids than round 1, clean, slow movement, a sub of their own.
    # L09: a glassy Reese: five saws and a quiet saw an octave up, open to ~1.4 kHz, chorus, wider
    ('Liquid - Glass Reese', 'L09', PHRASE, 'held',
     dict(_SAWS, advOscAUnison=5, advOscADetune=0.13, advOscASpread=0.6, advOscBOn=1, advOscBWave=2, advOscBOct=1,
          advOscBUnison=3, advOscBDetune=0.1, advOscBSpread=0.5, advOscBLevel=-19, advCutA=850, advResA=0.15, advKeyA=0.4, advMonoHz=250,
          advFxDrvModel=2, advFxDrv=2, advFxDrvMix=0.3, advChoMix=0.15, advChoRate=0.4, advChoDepth=0.3, advWidth=0.9,
          advAmpA=5, advAmpD=800, advAmpS=0.9, advAmpR=60)),
    # L10: FM velvet: a sine an octave up, phase-modulated by a sine a fifth over it; the modulation index falls with the
    # mod envelope (a soft electric attack that settles into a round tone)
    ('Liquid - FM Velvet', 'L10', PHRASE, 'held',
     dict(_ADV, advOscAOn=1, advOscAWave=0, advOscAOct=1, advOscALevel=-11, advOscAPmFrom=1, advOscAPm=0.12,
          advOscBOn=1, advOscBWave=0, advOscBOct=1, advOscBSemi=7, advOscBAudible=0, advOscBLevel=0,
          advMod1Src=6, advMod1Dst=11, advMod1Amt=0.35, advMenvA=1, advMenvD=260, advMenvS=0.15, advMenvR=100,
          advCutA=3000, lowCutHz=110, advMonoHz=200, advAmpA=4, advAmpD=700, advAmpS=0.9, advAmpR=55)),
    # L11: a vowel wavetable an octave up whose position drifts with a free whole-bar LFO (a slow "oo-aa")
    ('Liquid - Vowel Drift', 'L11', PHRASE, 'held',
     dict(_ADV, advOscAOn=1, advOscAWave=5, advOscATable=6, advOscAWtPos=0.3, advOscAOct=0, advOscAUnison=2,
          advOscADetune=0.08, advOscASpread=0.4, advOscALevel=-11, advLfo1Shape=0, advLfo1Sync=1, advLfo1Retrig=0,
          advMod1Src=1, advMod1Dst=23, advMod1Amt=0.25, advCutA=1000, advResA=0.1, advKeyA=0.3, lowCutHz=120,
          advMonoHz=250, advWidth=0.7, advAmpA=5, advAmpD=800, advAmpS=0.9, advAmpR=60)),
    # L12: hollow square: a narrow-detuned pulse through LP12 that opens an octave on each note and settles
    ('Liquid - Hollow Square', 'L12', PHRASE, 'held',
     dict(_ADV, advOscAOn=1, advOscAWave=3, advOscAOct=0, advOscAUnison=2, advOscADetune=0.07, advOscASpread=0.3,
          advOscALevel=-10, advFltAType=0, advCutA=450, advResA=0.15, advKeyA=0.5, advEnvA=0.7, advFenvA=2, advFenvD=320,
          advFenvS=0.3, advFenvR=150, lowCutHz=110, advMonoHz=220, advWidth=0.5, advAmpA=4, advAmpD=700, advAmpS=0.9,
          advAmpR=50)),
    # L13: rolling pluck: three saws whose filter snaps open 2 octaves and closes in 180 ms, over a held sub
    ('Liquid - Rolling Pluck', 'L13', PHRASE, 'held',
     dict(_SAWS, advOscADetune=0.12, advOscALevel=-5, advCutA=320, advResA=0.2, advKeyA=0.5, advEnvA=2.2, advFenvA=1,
          advFenvD=180, advFenvS=0.08, advFenvR=100, advWidth=0.6, advAmpA=3, advAmpD=700, advAmpS=0.92, advAmpR=50)),
    # L14: deep wobble: three saws through a resonant LP24 moved by a quarter-note sine (a slow Liquid wobble)
    ('Liquid - Deep Wobble', 'L14', PHRASE, 'held',
     dict(_SAWS, advOscADetune=0.15, advOscALevel=-7, advCutA=420, advResA=0.25, advKeyA=0.3, advLfo1Shape=0,
          advLfo1Sync=3, advLfo1Retrig=1, advMod1Src=1, advMod1Dst=14, advMod1Amt=0.12, advWidth=0.5,
          advAmpA=4, advAmpD=800, advAmpS=0.92, advAmpR=55)),
    # L15: harmonic sync: the hard-sync wavetable an octave up, its position swept by the mod envelope on each note
    ('Liquid - Sync Glow', 'L15', PHRASE, 'held',
     dict(_ADV, advOscAOn=1, advOscAWave=5, advOscATable=4, advOscAWtPos=0.15, advOscAOct=0, advOscAUnison=3,
          advOscADetune=0.1, advOscASpread=0.5, advOscALevel=-13, advMod1Src=6, advMod1Dst=23, advMod1Amt=0.35,
          advMenvA=2, advMenvD=420, advMenvS=0.1, advMenvR=150, advCutA=1000, advResA=0.1, advKeyA=0.3, lowCutHz=120,
          advMonoHz=250, advWidth=0.7, advAmpA=4, advAmpD=800, advAmpS=0.9, advAmpR=60)),
    # L16: organ sub: drawbar-like sines (the octave and the twelfth over the sub) with a touch of tape
    ('Liquid - Organ Sub', 'L16', PHRASE, 'held',
     dict(_ADV, advOscAOn=1, advOscAWave=0, advOscAOct=1, advOscALevel=-8, advOscBOn=1, advOscBWave=0, advOscBOct=1,
          advOscBSemi=7, advOscBLevel=-17, advFxDrvModel=2, advFxDrv=6, advFxDrvMix=0.4, advCutA=4000, lowCutHz=100,
          advMonoHz=200, advAmpA=5, advAmpD=700, advAmpS=0.95, advAmpR=50)),
]
DANCEFLOOR = [
    # ---- 2026-11-30: more Dancefloor sounds (the reference drops: centroid 405 Hz, flatness 0.45 - grit, side up to
    # -6 dB over 500 Hz, movement 7 dB at ~3 Hz). Subs for the Sub808 lane, Mid for Mid Bass A, Stab for Mid Bass B.
    # D01: a punchy sub: a fast 3-semitone pitch drop into a clean sine (a kick-like front for the drop's first note)
    ('Dancefloor - Sub Punch', 'D01', DF_PHRASE, 'sub',
     dict(_CLASSIC, attackMs=2, decaySeconds=0.7, sustain=0.95, releaseMs=30, punchSemitones=3, punchMs=14)),
    # D02: a driven sub: warmth and exact 3rd / 5th harmonics, heard on small speakers
    ('Dancefloor - Sub Drive', 'D02', DF_PHRASE, 'sub',
     dict(_ADV, advSubWarm=0.15, advSubH3=0.25, advSubH5=0.06, masterLimit=1, advAmpA=2, advAmpD=600, advAmpS=1, advAmpR=50)),
    # D03: a dark Reese: seven wide saws and a saw an octave down, LP24 at 1.8 kHz, tube drive, multiband
    ('Dancefloor - Mid Reese Dark', 'D03', DF_PHRASE, 'mid',
     dict(_MID, advOscAUnison=7, advOscADetune=0.34, advOscASpread=0.9, advOscALevel=-12, advOscBOn=1, advOscBWave=2,
          advOscBOct=-1, advOscBUnison=2, advOscBDetune=0.3, advOscBLevel=-14, advCutA=1800, advResA=0.25, advKeyA=0.25,
          advDrive=16, advFxDrvModel=3, advFxDrv=5, advMb=0.9, advMbTime=35, advWidth=1.1, advMidLevel=-10)),
    # D04: growl: the Growl wavetable, its position moved by an 8th-note triangle, iron drive
    ('Dancefloor - Mid Growl', 'D04', DF_PHRASE, 'mid',
     dict(_MID, advOscAWave=5, advOscATable=7, advOscAWtPos=0.4, advOscAUnison=5, advOscADetune=0.25, advOscASpread=0.6,
          advOscALevel=-12, advLfo1Shape=1, advLfo1Sync=4, advLfo1Retrig=1, advMod1Src=1, advMod1Dst=23, advMod1Amt=0.4,
          advCutA=2600, advResA=0.3, advKeyA=0.2, advDrive=20, advFxDrvModel=4, advFxDrv=12, advMb=0.85, advMbTime=40,
          advWidth=1.2, advMidLevel=-8)),
    # D05: FM neuro: a saw phase-modulated by a sine a fifth up, the index moved by a 16th-note square (a talking edge)
    ('Dancefloor - Mid FM Neuro', 'D05', DF_PHRASE, 'mid',
     dict(_MID, advOscAUnison=2, advOscADetune=0.12, advOscASpread=0.5, advOscALevel=-10, advOscAPmFrom=1, advOscAPm=0.25,
          advOscBOn=1, advOscBWave=0, advOscBSemi=7, advOscBAudible=0, advOscBLevel=0, advLfo1Shape=4, advLfo1Sync=5,
          advLfo1Retrig=1, advMod1Src=1, advMod1Dst=11, advMod1Amt=0.25, advCutA=3000, advResA=0.2, advDrive=12,
          advFxDrvModel=5, advFxDrv=6, advMb=0.9, advMbTime=30, advWidth=1.1, advMidLevel=-9)),
    # D06: a fast wobble: saws and a square an octave up through a resonant LP24 moved by an 8th-note sine
    ('Dancefloor - Mid Wobble Fast', 'D06', DF_PHRASE, 'mid',
     dict(_MID, advOscAUnison=4, advOscADetune=0.3, advOscASpread=0.4, advOscALevel=-7, advOscBOn=1, advOscBWave=3,
          advOscBOct=1, advOscBLevel=-18, advLfo1Shape=0, advLfo1Sync=4, advLfo1Retrig=1, advMod1Src=1, advMod1Dst=14,
          advMod1Amt=0.3, advCutA=1100, advResA=0.3, advDrive=15, advFxDrvModel=5, advFxDrv=18, advMb=0.9, advMbTime=70,
          lowCutHz=100, advWidth=1.25, advMidLevel=-7.5)),
    # D07: acid squelch: one saw, a hard resonant LP24 with a deep, fast filter envelope
    ('Dancefloor - Mid Acid Squelch', 'D07', DF_PHRASE, 'mid',
     dict(_MID, advOscALevel=-11, advCutA=420, advResA=0.75, advKeyA=0.3, advEnvA=3.4, advFenvA=1, advFenvD=95,
          advFenvS=0.05, advFenvR=80, advDrive=13, advFxDrvModel=2, advFxDrv=4, advMb=0.6, advMbTime=30, advMidLevel=-11)),
    # D08: fold: the Fold wavetable swept by the mod envelope on each note (a bright edge that folds back), wide
    ('Dancefloor - Mid Fold', 'D08', DF_PHRASE, 'mid',
     dict(_MID, mode=0, advOscAWave=5, advOscATable=5, advOscAWtPos=0.2, advOscAOct=1, advOscAUnison=4, advOscADetune=0.25,
          advOscASpread=0.6, advOscALevel=-11, advMod1Src=6, advMod1Dst=23, advMod1Amt=0.55, advMenvA=1, advMenvD=300,
          advMenvS=0.1, advCutA=3200, advResA=0.2, advDrive=16, advFxDrvModel=1, advFxDrv=10, advMb=0.85, advMbTime=40,
          advAmpA=1, advAmpD=300, advAmpS=0.45, advAmpR=60, lowCutHz=120, advWidth=1.5, advMidLevel=-12)),
    # D09: a hoover stab: seven wide saws and a saw an octave down, a short upward pitch scoop, LP24 opening with the
    # filter envelope
    ('Dancefloor - Stab Hoover', 'D09', DF_PHRASE, 'stab',
     dict(_STAB, advOscAUnison=7, advOscADetune=0.45, advOscASpread=0.9, advOscALevel=-6, advOscBOn=1, advOscBWave=2,
          advOscBOct=-1, advOscBUnison=3, advOscBDetune=0.3, advOscBLevel=-10, advMod1Src=6, advMod1Dst=1,
          advMod1Amt=-0.04, advMenvA=1, advMenvD=70, advMenvS=0, advCutA=900, advResA=0.2, advEnvA=2.5, advFenvD=220,
          advAmpD=350, advAmpS=0.35, advDrive=8, advFxDrvModel=3, advFxDrv=6, advFxDrvMix=0.6, advMb=0.6,
          advChoMix=0.25, advWidth=1.4)),
    # D10: a vowel stab: the Vowel wavetable, its position thrown by the filter envelope
    ('Dancefloor - Stab Vowel', 'D10', DF_PHRASE, 'stab',
     dict(_STAB, advOscAWave=5, advOscATable=6, advOscAWtPos=0.1, advOscAOct=1, advOscAUnison=3, advOscADetune=0.2,
          advOscASpread=0.7, advOscALevel=-6, advMod1Src=5, advMod1Dst=23, advMod1Amt=0.6, advCutA=1000, advResA=0.25,
          advEnvA=1.5, advFenvD=200, advAmpD=300, advAmpS=0.3, advDrive=9, advFxDrvModel=3, advFxDrv=6, advMb=0.6,
          advWidth=1.3)),
    # D11: a sync stab: the Hard Sync wavetable swept down by the mod envelope, a saw under it
    ('Dancefloor - Stab Sync', 'D11', DF_PHRASE, 'stab',
     dict(_STAB, advOscAWave=5, advOscATable=4, advOscAWtPos=0.7, advOscAOct=1, advOscAUnison=3, advOscADetune=0.2,
          advOscASpread=0.7, advOscALevel=-6, advOscBOn=1, advOscBWave=2, advOscBLevel=-14, advMod1Src=6, advMod1Dst=23,
          advMod1Amt=-0.6, advMenvA=1, advMenvD=180, advMenvS=0, advCutA=2200, advResA=0.2, advEnvA=1.0, advFenvD=200,
          advAmpD=280, advAmpS=0.25, advDrive=9, advFxDrvModel=4, advFxDrv=6, advMb=0.6, advWidth=1.3)),
]
# ---- 2026-12-01: DnB Jump-Up (HPDG research/jump-up). The recipes are the brief's typed BassSettings proposals,
# tools/jumpup_recipes.json (Jump_Up_Bass_Preset_Recipes.json, schema hpdg.jumpup.research-recipes.v1), converted
# field by field into the bank's keys (jumpup_row) from a clean explicit state: no Classic / Master leftover of another
# patch. Pilot first (the brief, section 13): S01, A01, A02, A05, B01, B02; the other 12 after listening.
JU_JSON = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'jumpup_recipes.json')
JU_PILOT = ['JU-S01', 'JU-A01', 'JU-A02', 'JU-A05', 'JU-B01', 'JU-B02']
# F minor, 174 BPM. Sub: F1 / Ab1 / Eb1, re-attacks, F1 held a bar. Mids (MIDI = sub + 12): the gates the grammar plays
# (a 16th, an 8th, a dotted 8th, a quarter), F2 held two beats for the pitch check.
JU_SUB_PHRASE = '29:0:2.5 29:2.5:1.5 32:4:3.5 27:8:4 29:12:4'
# Round 4 (maintainer: "8-bit, too high"): HPDG plays the mids in the sub's octave (MIDI 28-43), so the phrase sits there
# too (F1 = 29; the low cut leaves the fundamental to the Sub808)
JU_MID_PHRASE = ('29:0:0.5 29:0.75:0.25 29:1.5:0.75 32:2.5:0.5 29:3.5:0.25 29:4:1 27:6:0.5 29:7:0.25 29:8:0.5 '
                 '29:8.75:0.25 29:9.5:0.75 36:10.5:0.5 29:12:2')
# Round 6 ("the stab sounds dull"): HPDG plays Mid B an octave over the call (C3 .. C4), so the stabs are measured there
JU_STAB_PHRASE = ('41:0:0.5 41:0.75:0.25 41:1.5:0.75 44:2.5:0.5 41:3.5:0.25 41:4:1 39:6:0.5 41:7:0.25 41:8:0.5 '
                  '41:8.75:0.25 41:9.5:0.75 48:10.5:0.5 41:12:2')
# and brighter than the brief's near-clean sine-PM recipes: drive, unison, the FX shaper, multiband (on top of the JSON)
JU_OVERRIDES = {
    'JU-B01': dict(advOscAUnison=2, advOscADetune=0.08, advOscASpread=0.3, advDrive=8, advCutA=4500, advResA=0.22,
                   advFxShape=1, advFxShapeDrv=10, advFxShapeMix=0.45, advMb=0.4, advMbTime=25, advWidth=0.8),
    'JU-B02': dict(advDrive=6, advCutA=4200, advFxShape=2, advFxShapeDrv=8, advFxShapeMix=0.35, advFxDrvModel=3,
                   advFxDrv=6, advFxDrvMix=0.3, advMb=0.45, advMbTime=25, advWidth=0.85),
}
_JU_WAVES = {'AdvSine': 0, 'AdvTriangle': 1, 'AdvSaw': 2, 'AdvSquare': 3, 'AdvPulse': 4, 'AdvWavetable': 5}
_JU_FILTERS = {'LP12': 0, 'LP24': 1, 'HP12': 2, 'BP': 3, 'Vowel': 4}
_JU_MODES = {'Retrigger': 0, 'Legato': 1, 'Glide': 2}
_JU_SRC = ['ModNone', 'ModLfo1', 'ModLfo2', 'ModLfo3', 'ModLfo4', 'ModFilterEnv', 'ModModEnv', 'ModAmpEnv', 'ModVelocity']
_JU_DST = ['DestNone', 'DestPitch', 'DestOscAPitch', 'DestOscBPitch', 'DestOscCPitch', 'DestOscALevel', 'DestOscBLevel',
           'DestOscCLevel', 'DestOscAShape', 'DestOscBShape', 'DestOscCShape', 'DestOscAPm', 'DestOscBPm', 'DestOscCPm',
           'DestCutoffA', 'DestResoA', 'DestCutoffB', 'DestDrive', 'DestDetune', 'DestNoise', 'DestSub', 'DestWidth', 'DestAmp',
           'DestOscAWt', 'DestOscBWt', 'DestOscCWt']


def jumpup_row(s):
    """the brief's typed settings -> bank keys (BassAdvancedParams ids); every Advanced field written"""
    r = {'advEngine': 1 if s['engine'] == 'Advanced' else 0, 'busFilter': 0}
    for i, o in zip('ABC', s['advOsc']):
        p = f'advOsc{i}'
        r[p + 'On'] = int(bool(o['on']))
        if not o['on']:
            continue
        r.update({p + 'Wave': _JU_WAVES[o['wave']], p + 'Oct': o['octave'], p + 'Semi': o['semitones'], p + 'Fine': 0,
                  p + 'Level': o['levelDb'], p + 'Pan': o['pan'], p + 'Unison': o['unison'], p + 'Detune': o['detune'],
                  p + 'Spread': o['spread'], p + 'Shape': o['shape'], p + 'Phase': o['phase'],
                  p + 'RandPhase': int(bool(o['randomPhase'])), p + 'PmFrom': max(0, o['pmFrom']), p + 'Pm': o['pmAmount'],
                  p + 'Audible': int(bool(o['audible'])), p + 'Table': o['table'], p + 'WtPos': o['wtPos']})
    r.update({'advSubOn': int(s['advSubOn']), 'advSubWave': s['advSubWave'], 'advSubOct': s['advSubOctave'],
              'advSubLevel': s['advSubLevelDb'], 'advSubWarm': s['advSubWarm'], 'advSubH3': s['advSubH3'],
              'advSubH5': s['advSubH5'], 'advNoise': s['advNoiseDb'],
              'advFltAType': _JU_FILTERS[s['advFilterAType']], 'advCutA': s['advCutoffA'], 'advResA': s['advResoA'],
              'advKeyA': s['advKeyA'], 'advEnvA': s['advEnvA'], 'advDrive': s['advDriveDb'],
              'advFltBOn': int(s['advFilterBOn']), 'advFltBType': _JU_FILTERS[s['advFilterBType']], 'advCutB': s['advCutoffB'],
              'advResB': s['advResoB'], 'advFltPar': int(s['advFiltersParallel'])})
    for key, env in (('advAmp', 'advAmpEnv'), ('advFenv', 'advFilterEnv'), ('advMenv', 'advModEnv')):
        e = s[env]
        r.update({key + 'A': e['attackMs'], key + 'D': e['decayMs'], key + 'S': e['sustain'], key + 'R': e['releaseMs']})
    for n, l in enumerate(s['advLfo'], 1):
        r.update({f'advLfo{n}Shape': l['shape'], f'advLfo{n}Rate': l['rateHz'], f'advLfo{n}Sync': l['sync'],
                  f'advLfo{n}Retrig': int(bool(l['retrigger']))})
    for n, m in enumerate(s['advMod'], 1):
        r.update({f'advMod{n}Src': _JU_SRC.index(m['source']), f'advMod{n}Dst': _JU_DST.index(m['dest']), f'advMod{n}Amt': m['amount']})
    r.update({'advFxDrvModel': s['advFxDriveModel'], 'advFxDrv': s['advFxDriveDb'], 'advFxDrvMix': s['advFxDriveMix'],
              'advMb': s['advMultiband'], 'advMbTime': s['advMultibandMs'], 'advChoMix': s['advChorusMix'],
              'advChoRate': s['advChorusRateHz'], 'advChoDepth': s['advChorusDepth'], 'advWidth': s['advWidth'],
              'advMonoHz': s['advMonoHz'], 'advMidLevel': s['advMidDb'], 'lowCutHz': s['lowCutHz'], 'mode': _JU_MODES[s['mode']],
              'glideMs': s['glideMs'], 'tuneSemitones': s['tuneSemitones'], 'velocity': s['velocity'],
              'masterLimit': s['masterLimit'], 'masterSub': s['masterSub'], 'masterWidth': s['masterWidth'],
              'masterHarmonics': s['masterHarmonics'], 'masterDynamics': s['masterDynamics'],
              'masterLowGainDb': s['masterLowGainDb']})
    return r


# ---- 2026-12-01, round 2: Mid Bass A sounds after five production tutorials (HPDG docs/audit/DNB_JUMP_UP_TUTORIALS.md),
# built on the Advanced additions of the same day (LFO Envelope Mode / Dotted / Peak, LFO Depth targets, FX Shaper).
# Mids: no sub (Sub808 is the sub), low cut, mono low-mid, Retrigger; F2 (MIDI 41) is the hook's register.
_JU_MID = dict(_ADV, mode=0, advSubOn=0, masterLimit=0, advOscAOn=1, advOscAOct=0, advOscAUnison=1, advOscBOn=0, advOscCOn=0,
               lowCutHz=110, advMonoHz=160, advWidth=0.7, advAmpA=2, advAmpD=400, advAmpS=1, advAmpR=40)
JUMPUP_ROUND2 = [
    # W01 womp (Inverse Audio / Amplify): saw + a vowel wavetable an octave up that phase-modulates it; LP24; LFO 1 drawn as an
    # envelope (one 1/4 cycle per note, peak at 0.22: a fast rise, a slow fall) on both levels and the cutoff; hard clip after
    ('Jump-Up - Mid Womp', 'JU-W01', JU_MID_PHRASE, 'mid',
     dict(_JU_MID, advOscAWave=2, advOscALevel=-14, advOscAPmFrom=1, advOscAPm=0.15,
          advOscBOn=1, advOscBWave=5, advOscBTable=6, advOscBWtPos=0.45, advOscBOct=1, advOscBLevel=-18, advOscBAudible=1,
          advFltAType=1, advCutA=420, advResA=0.22, advKeyA=0.3,
          advLfo1Shape=1, advLfo1Sync=3, advLfo1Env=1, advLfo1Peak=0.22, advLfo1Retrig=1,
          advMod1Src=1, advMod1Dst=5, advMod1Amt=0.4, advMod2Src=1, advMod2Dst=6, advMod2Amt=0.4,
          advMod3Src=1, advMod3Dst=14, advMod3Amt=0.45,
          advFxShape=1, advFxShapeDrv=12, advFxShapeMix=0.65, advMb=0.45, advMbTime=40, advChoMix=0.12)),
    # W02 square wub (STRANJAH, the G-Dub / Taxman era): square + square an octave up, LP24 low and a little resonant, the
    # filter envelope opens slowly and closes (attack 90 ms, no sustain): the "wub"; a touch of tube
    ('Jump-Up - Mid Square Wub', 'JU-W02', JU_MID_PHRASE, 'mid',
     # round 4 ("8-bit"): a detuned unison square and a saw an octave up instead of a second bare square, more tube
     dict(_JU_MID, advOscAWave=3, advOscALevel=-12, advOscAUnison=3, advOscADetune=0.14, advOscASpread=0.3,
          advOscBOn=1, advOscBWave=2, advOscBOct=1, advOscBLevel=-19, advOscBUnison=2, advOscBDetune=0.1,
          advFltAType=1, advCutA=300, advResA=0.32, advEnvA=2.6, advFenvA=90, advFenvD=240, advFenvS=0, advFenvR=60,
          advDrive=8, advFxDrvModel=3, advFxDrv=9, advFxDrvMix=0.35, advMb=0.35, advMbTime=40, advAmpA=3, advAmpR=45)),
    # W03 pitch-bend wobble (STRANJAH: the Taxman sound): one square, LP24; the mod env bends the note down from +7 st in
    # ~150 ms; a 1/8 sine wobble on the cutoff whose depth grows over the note (filter env at -1 on LFO 1 Depth); some fold
    ('Jump-Up - Mid Pitch Wobble', 'JU-W03', JU_MID_PHRASE, 'mid',
     # round 4 ("8-bit"): the square as a 2-voice detuned unison with a quiet saw under it, tube in front of the fold
     dict(_JU_MID, advOscAWave=3, advOscALevel=-11, advOscAUnison=2, advOscADetune=0.1, advOscASpread=0.25,
          advOscBOn=1, advOscBWave=2, advOscBLevel=-20, advDrive=6, advFxDrvModel=3, advFxDrv=6, advFxDrvMix=0.3,
          advFltAType=1, advCutA=380, advResA=0.3,
          advMenvA=1, advMenvD=150, advMenvS=0, advMenvR=40, advMod1Src=6, advMod1Dst=2, advMod1Amt=0.29,
          advLfo1Shape=0, advLfo1Sync=4, advLfo1Retrig=1, advMod2Src=1, advMod2Dst=14, advMod2Amt=0.45,
          advFenvA=1, advFenvD=700, advFenvS=0, advFenvR=60, advMod3Src=5, advMod3Dst=26, advMod3Amt=-1,
          advFxShape=2, advFxShapeDrv=6, advFxShapeMix=0.3)),
    # W04 fifth roller (DNB Academy, Sonance Sounds): saw + saw a fifth up, LP12 with a retriggered 1/8 one-way LFO on the
    # cutoff, a short pitch drop at each attack (2 st in ~40 ms), hard clip and multiband for the grit
    ('Jump-Up - Mid Fifth Roller', 'JU-W04', JU_MID_PHRASE, 'mid',
     # round 4: a 3-voice detuned unison saw (a bare saw read as a chip voice)
     dict(_JU_MID, advOscAWave=2, advOscALevel=-13, advOscAUnison=3, advOscADetune=0.12, advOscASpread=0.3,
          advOscBOn=1, advOscBWave=2, advOscBSemi=7, advOscBLevel=-16,
          advFltAType=0, advCutA=520, advResA=0.18, advKeyA=0.3,
          advLfo1Shape=3, advLfo1Sync=4, advLfo1Retrig=1, advMod1Src=1, advMod1Dst=14, advMod1Amt=0.35,
          advMenvA=1, advMenvD=40, advMenvS=0, advMenvR=30, advMod2Src=6, advMod2Dst=1, advMod2Amt=0.083,
          advFxShape=1, advFxShapeDrv=14, advFxShapeMix=0.55, advMb=0.4, advMbTime=35)),
]


def jumpup_recipes(ids=None):
    presets = json.load(open(JU_JSON, encoding='utf-8'))['presets']
    out = []
    for p in presets:
        if ids is not None and p['id'] not in ids:
            continue
        kind = {'Sub': 'sub', 'MidA': 'mid', 'MidB': 'stab'}[p['role']]
        phrase = JU_SUB_PHRASE if kind == 'sub' else JU_STAB_PHRASE if kind == 'stab' else JU_MID_PHRASE
        out.append((p['displayName'], p['id'], phrase, kind, dict(jumpup_row(p['settings']), **JU_OVERRIDES.get(p['id'], {}))))
    return out


LIQUID_LEVEL_REFS = ['Dancefloor - Sub Clean', 'Dancefloor - Sub Warm', 'Dancefloor - Sub Heavy', 'Dancefloor - Sub Harmonic',
                     'Liquid - Long Warm Clean', 'Liquid - Warm Clean', 'Liquid - Long Dark', 'Liquid - Long Bright Clean']
DF_LEVEL_REFS = {
    'sub': ['Dancefloor - Sub Clean', 'Dancefloor - Sub Warm', 'Dancefloor - Sub Heavy', 'Dancefloor - Sub Harmonic'],
    'mid': ['Dancefloor - Mid Reese', 'Dancefloor - Mid Wide Reese', 'Dancefloor - Mid Acid', 'Dancefloor - Mid Wobble',
            'Dancefloor - Mid Pulse'],
    'stab': ['Dancefloor - Stab Saw', 'Dancefloor - Stab Short', 'Dancefloor - Stab Roll Pulse', 'Dancefloor - Stab Square'],
}


def kv(s):
    # the bank reads every value as a number (getDoubleValue): whole numbers are written without a point
    return ' '.join(f'{k}={int(v)}' if float(v).is_integer() else f'{k}={float(v):.6g}' for k, v in s.items())


def bank_rows():
    rows = {}
    for path in (BANK, LATER):
        for line in open(path, encoding='utf-8'):
            line = line.strip()
            if line.startswith('{ "'):
                parts = line.split('"')
                rows[parts[3]] = parts[5]
    return rows


def render(exe, work, items, bpm):
    """items: (name, settings row, phrase); one WAV per item in <work>"""
    os.makedirs(work, exist_ok=True)
    spec = os.path.join(work, 'spec.txt')
    with open(spec, 'w', encoding='utf-8') as f:
        for name, row, phrase in items:
            f.write(f'{name}|{row}|{phrase}\n')
    subprocess.run([exe, '--adv-render', spec, work, str(bpm)], check=True, stdout=subprocess.DEVNULL)


def parse_phrase(text):
    return [(int(a), float(b), float(c)) for a, b, c in (t.split(':') for t in text.split())]


def band(x, sr, lo, hi):
    return sosfiltfilt(butter(4, [lo, hi], btype='band', fs=sr, output='sos'), x)


def f0_cents(y, sr, note):
    """f0 by the zero crossings of y (a slice of a band filtered whole), against the note and its octaves"""
    s = np.signbit(y)
    idx = np.where(s[:-1] & ~s[1:])[0]
    if len(idx) < 4:
        return float('nan')
    frac = idx + (-y[idx]) / (y[idx + 1] - y[idx])
    hz = (len(frac) - 1) * sr / (frac[-1] - frac[0])
    want = 440 * 2 ** ((note - 69) / 12)
    return min((1200 * np.log2(hz / (want * 2 ** o)) for o in (-1, 0, 1, 2, 3)), key=abs)


def harmonic_cents(y, sr, note):
    """mids / stabs (low-cut, unison saws: zero crossings of a band hold several harmonics): the strongest spectral
    peak within +-60 cents of the note's harmonics 2-8, parabolic interpolation, its offset from that harmonic"""
    n = 1 << int(np.ceil(np.log2(len(y) * 4)))
    spec = np.abs(np.fft.rfft(y * np.hanning(len(y)), n))
    hz = np.fft.rfftfreq(n, 1 / sr)
    f = 440 * 2 ** ((note - 69) / 12)
    best = (0.0, float('nan'))
    for k in range(2, 9):
        sel = np.where((hz > k * f * 2 ** (-60 / 1200)) & (hz < k * f * 2 ** (60 / 1200)))[0]
        if len(sel) < 3:
            continue
        i = sel[np.argmax(spec[sel])]
        if spec[i] <= best[0] or i <= 0 or i + 1 >= len(spec):
            continue
        l, c, r = np.log(spec[i - 1] + 1e-20), np.log(spec[i] + 1e-20), np.log(spec[i + 1] + 1e-20)
        shift = 0.5 * (l - r) / (l - 2 * c + r) if (l - 2 * c + r) != 0 else 0.0
        best = (spec[i], 1200 * np.log2((hz[i] + shift * (hz[1] - hz[0])) / (k * f)))
    return best[1]


def measure(path, phrase, bpm, held, kind):
    x, sr = sf.read(path, always_2d=True, dtype='float64')
    if x.shape[1] == 1:
        x = np.repeat(x, 2, axis=1)
    m = x.mean(axis=1)
    spb = sr * 60 / bpm
    out = {'rms': 10 * np.log10(np.mean(x ** 2) + 1e-20), 'peak': 20 * np.log10(np.max(np.abs(x)) + 1e-20),
           'nan': int(np.isnan(x).sum()), 'clip': int((np.abs(x) >= 0.999).sum()), 'dc': float(np.abs(x.mean(axis=0)).max())}
    sub = band(m, sr, 30, 100)
    m100 = m - sosfiltfilt(butter(4, 100, btype='high', fs=sr, output='sos'), m)
    out['mid_db'] = float(10 * np.log10((np.sum(band(m, sr, 100, 1000) ** 2) + 1e-20) / (np.sum(m100 ** 2) + 1e-20)))
    mids = kind in ('mid', 'stab')
    pitch = band(m, sr, 30, 110)
    cents = []
    for note, start, length in phrase:
        a, b = int(start * spb + 0.12 * sr), int((start + min(length, 4.0)) * spb - 0.03 * sr)
        if b - a > 0.15 * sr:
            cents.append(harmonic_cents(m[a:b], sr, note) if mids else f0_cents(pitch[a:b], sr, note))
    out['f0_cents_max'] = float(np.nanmax(np.abs(cents))) if cents and not np.all(np.isnan(cents)) else float('nan')
    note, start, length = held
    a, b = int(start * spb), int((start + length) * spb)
    h = sub[a:b]
    hop = int(0.02 * sr)
    frames = np.array([np.sqrt(np.mean(h[i:i + hop] ** 2)) for i in range(int(0.15 * sr), len(h) - int(0.05 * sr) - hop, hop)])
    fdb = 20 * np.log10(frames + 1e-12)
    t = np.arange(len(fdb))
    resid = fdb - np.polyval(np.polyfit(t, fdb, 2), t)
    out['beat_db'] = float(resid.max() - resid.min())
    early, late = np.sqrt(np.mean(h[int(0.1 * sr):int(0.2 * sr)] ** 2)), np.sqrt(np.mean(h[-int(0.1 * sr):] ** 2))
    out['hold_db'] = float(20 * np.log10((late + 1e-12) / (early + 1e-12)))
    # DC over the held note's steady part (0.3 s on): a short phrase's note starts (each a first half-wave) move the
    # whole file's mean by ~2e-3 with no offset at all (the released Sub Heavy / Harmonic read the same)
    # a whole number of the note's periods: a partial period of a 35 Hz note alone moves the mean by ~2e-3
    period = sr / (440 * 2 ** ((note - 69) / 12))
    steady = x[a + int(0.3 * sr):b]
    steady = steady[:int(int(len(steady) / period) * period)]
    out['dc'] = float(np.abs(steady.mean(axis=0)).max())
    out['profile'] = BP.profile(x[:, 0], x[:, 1], sr)
    return out


def verdict(m, kind):
    fails = []
    if m['nan'] or m['clip']:
        fails.append('nan/clip')
    if m['dc'] > 1e-3:
        fails.append('dc')
    if m['peak'] > -1.0:
        fails.append('peak')
    # mids / stabs: the released Mid / Stab rows read 4-19 cents by the harmonic peak (unison and wobble smear it):
    # a guard against a wrong note or a detuned layer, not a tuning measurement
    if not m['f0_cents_max'] <= (20.0 if kind in ('mid', 'stab') else 5.0):
        fails.append('pitch')
    if kind in ('sub', 'held') and m['beat_db'] > 3.0:
        fails.append('beating')
    if kind in ('sub', 'held') and m['hold_db'] < -6.0:
        fails.append('dies')
    return 'ok' if not fails else ','.join(fails)


def main():
    a = sys.argv[1:]
    exe, work = a[0], a[1]
    style = a[a.index('--style') + 1]
    refs_path = a[a.index('--refs') + 1] if '--refs' in a else None
    write = '--write' in a
    cfg = STYLE[style]
    bpm, held = cfg['bpm'], cfg['held']
    if style == 'jumpup':  # --ids JU-S01,JU-A01 (default: the pilot six); --ids all: the 18
        ids = a[a.index('--ids') + 1] if '--ids' in a else ','.join(JU_PILOT)
        if ids == 'round2':  # the tutorial-based mids (JUMPUP_ROUND2)
            recipes = JUMPUP_ROUND2
        else:
            recipes = jumpup_recipes(None if ids == 'all' else ids.split(','))
    else:
        recipes = LIQUID if style == 'liquid' else DANCEFLOOR
    ref_profile = json.load(open(refs_path))['mean'] if refs_path else None
    bank = bank_rows()

    # 1 level targets: the bank's group presets as the bank plays them on the style's phrase (Jump-Up: the released
    # Dancefloor subs / mids / stabs, each group on the Jump-Up phrase its own presets play)
    groups = {'all': LIQUID_LEVEL_REFS} if style == 'liquid' else DF_LEVEL_REFS
    phrase0 = PHRASE if style == 'liquid' else DF_PHRASE
    group_phrase = (lambda g: JU_SUB_PHRASE if g == 'sub' else JU_MID_PHRASE) if style == 'jumpup' else (lambda g: phrase0)
    refs = [(n, bank[n], group_phrase(g)) for g, names in groups.items() for n in names if n in bank]
    render(exe, os.path.join(work, 'ref'), refs, bpm)
    ref_m = {n: measure(os.path.join(work, 'ref', n + '.wav'), parse_phrase(p), bpm, held,
                        next(g for g, ns in groups.items() if n in ns)) for n, _, p in refs}
    target = {g: float(np.median([ref_m[n]['rms'] for n in ns if n in ref_m])) for g, ns in groups.items()}
    if style == 'jumpup':
        # Jump-Up's hook leads (maintainer 2026-12-01: "nothing changed" - in HPDG the Dancefloor-level mids sat 16 dB
        # under the sub, -33 vs -17 dB RMS): the mids ~3 dB and the stabs ~5 dB under the sub group's level; peaks
        # still capped at -1 dBFS below
        target['mid'], target['stab'] = target['sub'] - 3.0, target['sub'] - 2.0  # stabs: -2 (round 6, were -5: pale)
    print('level targets:', {g: round(v, 2) for g, v in target.items()})

    def group(kind):
        return 'all' if style == 'liquid' else ('sub' if kind in ('sub', 'held', 'short') else kind)

    # 2 raw renders, gains
    # Jump-Up mids / stabs take their level as FX Output (after the shaper's ceiling and the multiband's targets, which
    # would undo a gain in front of them); everything else as gainDb
    post = lambda kind: style == 'jumpup' and kind in ('mid', 'stab')
    level = lambda s, kind, g: dict(s, gainDb=0, advFxOut=g) if post(kind) else dict(s, gainDb=g)
    render(exe, os.path.join(work, 'raw'), [(n, kv(level(s, k, 0)), p) for n, _, p, k, s in recipes], bpm)
    gains = {}
    for n, rid, p, kind, s in recipes:
        m = measure(os.path.join(work, 'raw', n + '.wav'), parse_phrase(p), bpm, held, kind)
        g = target[group(kind)] - m['rms']
        if m['peak'] + g > -1.2:
            print(f'  {rid}: peak would be {m["peak"] + g:.1f} dBFS at the target level: lowered')
            g = -1.2 - m['peak']
        gains[n] = round(g, 3)
    # 3 final renders, report. The renders are integer WAVs: a raw peak over 0 dBFS reads as 0.00 (clipped), so the
    # gain above can still be too high; lower and render again while a peak sits over -1 dBFS (at most 4 times)
    for attempt in range(5):
        final = [(n, kv(level(s, k, gains[n])), p) for n, _, p, k, s in recipes]
        render(exe, os.path.join(work, 'final'), final, bpm)
        hot = []
        for n, rid, p, kind, s in recipes:
            pk = measure(os.path.join(work, 'final', n + '.wav'), parse_phrase(p), bpm, held, kind)['peak']
            if pk > -1.0:
                hot.append(rid)
                gains[n] = round(gains[n] - (pk + 1.2) - (3.0 if pk > -0.05 else 0.0), 3)
        if not hot or attempt == 4:
            break
        print(f'  over -1 dBFS after levelling: {", ".join(hot)}: lowered, rendered again')
    head = 'id\tname\tkind\tgainDb\trms\tpeak\tmid_db\tf0c\tbeat\thold\tcentroid\tflat\tside(<120,-500,-2k,>2k)\tmove_db@Hz\tdist\tverdict'
    lines, rows = [head], {}

    def line(rid, n, kind, g, m):
        pr = m['profile']
        dist = BP.distance(pr, ref_profile)[0] if ref_profile else float('nan')
        side = ','.join(f'{v:.0f}' for v in pr['side'])
        return (f'{rid}\t{n}\t{kind}\t{g}\t{m["rms"]:.2f}\t{m["peak"]:.2f}\t{m["mid_db"]:.1f}\t{m["f0_cents_max"]:.1f}\t'
                f'{m["beat_db"]:.2f}\t{m["hold_db"]:.2f}\t{pr["centroid"]:.0f}\t{pr["flatness"]:.3f}\t{side}\t'
                f'{pr["movement"]["depth_db"]:.1f}@{pr["movement"]["rate_hz"]:.1f}\t{dist:.1f}')

    for (n, rid, p, kind, s), (_, row, _) in zip(recipes, final):
        m = measure(os.path.join(work, 'final', n + '.wav'), parse_phrase(p), bpm, held, kind)
        lines.append(line(rid, n, kind, gains[n], m) + '\t' + verdict(m, kind))
        rows[n] = row
    for n, _, _ in refs:
        lines.append(line('bank', n, '-', '-', ref_m[n]) + '\t-')
    if ref_profile:
        rp = ref_profile
        lines.append(f'refs\t(reference records, mean)\t-\t-\t-\t-\t-\t-\t-\t-\t{rp["centroid"]:.0f}\t{rp["flatness"]:.3f}\t'
                     f'{",".join(f"{v:.0f}" for v in rp["side"])}\t{rp["movement"]["depth_db"]:.1f}@{rp["movement"]["rate_hz"]:.1f}\t0\t-')
    text = '\n'.join(lines) + '\n'
    open(os.path.join(work, f'{style}_report.tsv'), 'w', encoding='utf-8', newline='\n').write(text)
    print(text)
    if write:
        names = {n for n, *_ in recipes}
        keep = [l for l in open(LATER, encoding='utf-8').read().splitlines()
                if not (('"Liquid - ' in l) if style == 'liquid' else any(f'"{n}"' in l for n in names))]
        keep += [f'{{ "DnB", "{n}", "{rows[n]}" }},' for n, *_ in recipes]
        open(LATER, 'w', encoding='utf-8', newline='\n').write('\n'.join(keep) + '\n')
        print('written:', LATER)


if __name__ == '__main__':
    main()
