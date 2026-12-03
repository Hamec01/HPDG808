"""DnB Neurofunk bass presets (NF-S01, NF-A01..A04, NF-B01): recipes, render, measure, level, write.

The canonical source of the "Neurofunk - Sub / Mid / Stab" Advanced rows of Source/Bass808/BassFactoryPresetsLater.inc
(the four Classic "Neurofunk - " rows of BassFactoryPresets.inc stay as they are: legacy, same names, same positions).

usage: python -I tools/neurofunk_presets.py <HPDG_Bass808Snapshot.exe> <work folder> [--ids NF-S01,NF-A01] [--recipe-only]
       [--write]

Recipes: tools/neurofunk_recipes.json (the Neurofunk research brief's typed BassSettings proposals, schema
hpdg-research-recipe-v1, SHA-256 f2ad738e...2d06) converted field by field (nf_row) from a clean explicit Advanced state,
then the P1 overrides below (each with the measured reason; HPDG docs/audit/DNB_NEUROFUNK_P1.md).
--recipe-only renders the brief's values without the overrides (the "recipe as written" A/B leg).

Every render goes through the whole plugin path (HPDG_Bass808Snapshot --adv-render, 48 kHz, 256-sample blocks,
velocity 0.9). Levels: subs to the released DnB sub group's median RMS on the sub phrase; bodies 3 dB and replies 2 dB
under it on the mid phrase (the Jump-Up hook rule), peaks under -1 dBFS (FX Output for bodies / replies: after the
shaper's ceiling and the multiband, which would undo a gain in front of them).
"""
import json
import os
import subprocess
import sys

import numpy as np
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dnb_presets as DP  # noqa: E402  (bank parsing, phrases, f0 / beating / dc measures, kv)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NF_JSON = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'neurofunk_recipes.json')
CORE = ['NF-S01', 'NF-A01', 'NF-A02', 'NF-A03', 'NF-A04', 'NF-B01']
BPM = 174.0

# ---------------------------------------------------------------------------------------------------- phrases
# F minor, 174 BPM. Sub: the HPDG Neurofunk register (baseline p05 / p50 / p95: MIDI 32 / 36 / 46): F1 held, Ab1, Eb1,
# a re-attack and F1 held a whole bar (the held note of the pitch / beating checks).
NF_SUB_PHRASE = '29:0:3 29:3:1 32:4:2.5 27:6.5:1.5 29:8:4 29:12:4'
# Bodies: the brief's seed motifs (64-lattice -> beats: 16 per beat) in the sub's octave (HPDG plays the mids there; the
# low cut leaves the fundamental to the sub). Bar 1 Dark Roll 0:20 26:12 44:12, bar 2 Broken Machine 0:12 18:8 32:14
# 52:8 with a b2 (Gb1) tension and its return, bar 3-4 Long Pressure 0:36 44:12 + F1 held (pitch check).
NF_MID_PHRASE = ('29:0:1.25 29:1.625:0.75 32:2.75:0.75 '
                 '29:4:0.75 30:5.125:0.5 29:6:0.875 27:7.25:0.5 '
                 '29:8:2.25 36:10.75:0.75 29:12:4')
# Replies: short answers (1/16 .. dotted 8th) in the body's register
NF_REPLY_PHRASE = '29:0.75:0.25 32:1.75:0.5 29:3:0.375 36:4.75:0.25 29:6.5:0.5 34:7.5:0.25 29:8.75:0.375 29:12:2'
HELD = (29, 12.0, 4.0)

# ---------------------------------------------------------------------------------------------------- recipes -> rows
_WAVES = {'AdvSine': 0, 'AdvTriangle': 1, 'AdvSaw': 2, 'AdvSquare': 3, 'AdvPulse': 4, 'AdvWavetable': 5}
_FILTERS = {'LP12': 0, 'LP24': 1, 'HP12': 2, 'BP': 3}
_MODES = {'Retrigger': 0, 'Legato': 1, 'Glide': 2}
_SRC = ['ModNone', 'ModLfo1', 'ModLfo2', 'ModLfo3', 'ModLfo4', 'ModFilterEnv', 'ModModEnv', 'ModAmpEnv', 'ModVelocity',
        'ModNote']
_DST = ['DestNone', 'DestPitch', 'DestOscAPitch', 'DestOscBPitch', 'DestOscCPitch', 'DestOscALevel', 'DestOscBLevel',
        'DestOscCLevel', 'DestOscAShape', 'DestOscBShape', 'DestOscCShape', 'DestOscAPm', 'DestOscBPm', 'DestOscCPm',
        'DestCutoffA', 'DestResoA', 'DestCutoffB', 'DestDrive', 'DestDetune', 'DestNoise', 'DestSub', 'DestWidth', 'DestAmp',
        'DestOscAWt', 'DestOscBWt', 'DestOscCWt', 'DestLfo1Depth', 'DestLfo2Depth', 'DestLfo3Depth', 'DestLfo4Depth']
# the Classic fields an Advanced sound still passes through (BassSettings: bus filter, low cut, gain, the master section):
# written explicitly so no default of another genre leaks in
_SHARED = {'busFilter': 0, 'masterSub': 0, 'masterSubHz': 30, 'masterFreqHz': 120, 'masterLowGainDb': 0, 'masterWidth': 0,
           'masterHarmType': 0, 'masterHarmonics': 0, 'masterHarmSide': 0.5, 'masterDampenHz': 2000,
           'masterThresholdDb': -12, 'masterReleaseMs': 150, 'masterDynamics': 0, 'masterLimit': 0}


def nf_row(s):
    """the brief's typed settings -> bank keys (BassAdvancedParams ids); every Advanced field written, nothing dropped
    (the Jump-Up converter wrote Fine 0 and left LFO Envelope / Dotted / Peak, the FX shaper and FX Output at their
    defaults: NF-A01's OSC B +8 cents and NF-A02's LFO envelope need them)"""
    r = dict(_SHARED, advEngine=1 if s['engine'] == 'Advanced' else 0)
    for i, o in zip('ABC', s['advOsc']):
        p = f'advOsc{i}'
        r.update({p + 'On': int(bool(o['on'])), p + 'Wave': _WAVES[o['wave']], p + 'Oct': o['octave'], p + 'Semi': o['semitones'],
                  p + 'Fine': o['fine'], p + 'Level': o['levelDb'], p + 'Pan': o['pan'], p + 'Unison': o['unison'],
                  p + 'Detune': o['detune'], p + 'Spread': o['spread'], p + 'Shape': o['shape'], p + 'Phase': o['phase'],
                  p + 'RandPhase': int(bool(o['randomPhase'])), p + 'PmFrom': max(0, o['pmFrom']), p + 'Pm': o['pmAmount'],
                  p + 'Audible': int(bool(o['audible'])), p + 'Table': o['table'], p + 'WtPos': o['wtPos']})
    r.update({'advSubOn': int(bool(s['advSubOn'])), 'advSubWave': s['advSubWave'], 'advSubOct': s['advSubOctave'],
              'advSubLevel': s['advSubLevelDb'], 'advSubWarm': s['advSubWarm'], 'advSubH3': s['advSubH3'],
              'advSubH5': s['advSubH5'], 'advNoise': s['advNoiseDb'],
              'advFltAType': _FILTERS[s['advFilterAType']], 'advCutA': s['advCutoffA'], 'advResA': s['advResoA'],
              'advKeyA': s['advKeyA'], 'advEnvA': s['advEnvA'], 'advDrive': s['advDriveDb'],
              'advFltBOn': int(bool(s['advFilterBOn'])), 'advFltBType': _FILTERS[s['advFilterBType']],
              'advCutB': s['advCutoffB'], 'advResB': s['advResoB'], 'advFltPar': int(bool(s['advFiltersParallel']))})
    for key, env in (('advAmp', 'advAmpEnv'), ('advFenv', 'advFilterEnv'), ('advMenv', 'advModEnv')):
        e = s[env]
        r.update({key + 'A': e['attackMs'], key + 'D': e['decayMs'], key + 'S': e['sustain'], key + 'R': e['releaseMs']})
    for n, l in enumerate(s['advLfo'], 1):
        r.update({f'advLfo{n}Shape': l['shape'], f'advLfo{n}Rate': l['rateHz'], f'advLfo{n}Sync': l['sync'],
                  f'advLfo{n}Retrig': int(bool(l['retrigger'])), f'advLfo{n}Env': int(bool(l['envMode'])),
                  f'advLfo{n}Dot': int(bool(l['dotted'])), f'advLfo{n}Peak': l['peak']})
    for n, m in enumerate(s['advMod'], 1):
        r.update({f'advMod{n}Src': _SRC.index(m['source']), f'advMod{n}Dst': _DST.index(m['dest']), f'advMod{n}Amt': m['amount']})
    r.update({'advFxDrvModel': s['advFxDriveModel'], 'advFxDrv': s['advFxDriveDb'], 'advFxDrvMix': s['advFxDriveMix'],
              'advFxShape': s['advFxShape'], 'advFxShapeDrv': s['advFxShapeDb'], 'advFxShapeMix': s['advFxShapeMix'],
              'advFxOut': s['advFxOutDb'], 'advMb': s['advMultiband'], 'advMbTime': s['advMultibandMs'],
              'advChoMix': s['advChorusMix'], 'advChoRate': s['advChorusRateHz'], 'advChoDepth': s['advChorusDepth'],
              'advWidth': s['advWidth'], 'advMonoHz': s['advMonoHz'], 'advMidLevel': s['advMidDb'],
              'advDrawA': int(bool(s['advDrawA'])), 'advSampleOn': int(bool(s['advSampleOn'])), 'lowCutHz': s['lowCutHz'],
              'mode': _MODES[s['mode']], 'glideMs': s['glideMs'], 'tuneSemitones': s['tuneSemitones'],
              'velocity': s['velocity'], 'gainDb': s['gainDb'], 'masterLimit': int(bool(s['masterLimit'])),
              'masterSub': s['masterSub'], 'masterWidth': s['masterWidth'], 'masterHarmonics': s['masterHarmonics'],
              'masterDynamics': s['masterDynamics']})
    return r


# ---------------------------------------------------------------------------------------------------- P1 overrides
# Filled from the measured A/B against the pack references (HPDG quality-lab/neurofunk-2026-12/p1): each entry says what
# was heard / measured on the recipe as written and which reference property it moves toward.
OVERRIDES = {
    # advMbFast (Multiband Fast Attack, HPDG808 2026-12-03): with the multiband at .8-1 a note after a gap passed at the
    # lift the gap earned: A03's crest 24.6 dB on the mid phrase (peak-capped 10 dB under the body level) -> 13.4 dB.
    # Measured on the pack references' own notes and gates, loudness matched (HPDG quality-lab/neurofunk-2026-12/scripts/
    # nf_p1_tune.py, nf_p1_ref_ab.py; bodies / replies summed with NF-S01 at the leveling rule). Distances: r0 recipe ->
    # these values, see HPDG docs/audit/DNB_NEUROFUNK_P1.md.
    # S01, recipe: sub .89 / body .11, the Redpill FM sub .86 / .14: a little H3, H5 and warmth (stays a pure sub; the
    # Infektion Big Sub's body layer .34 is left to the mids)
    'NF-S01': {'advSubH3': 0.1, 'advSubH5': 0.03, 'advSubWarm': 0.6},
    # A01, recipe: log-centroid std .43 oct / range 1.4 vs 5reese1 / 3 1.3 / 3.8 (their sweep runs 80 -> 880 Hz about twice
    # a second, the low end dipping at the top): a resonant band-pass swept by a sine LFO every 2 beats, the FX drive, the
    # multiband pulling the top up, wider unison with random phase, chorus, mono under 120 Hz
    'NF-A01': {'advFltAType': 3, 'advCutA': 300, 'advResA': 0.6, 'advLfo1Shape': 0, 'advLfo1Sync': 2, 'advMod1Amt': 0.6,
               'advMod2Amt': 0.2, 'advOscAUnison': 5, 'advOscADetune': 0.3, 'advOscASpread': 0.85, 'advOscARandPhase': 1,
               'advOscBPan': 0.3, 'advFxDrvModel': 1, 'advFxDrv': 8, 'advFxDrvMix': 1, 'advMb': 0.8, 'advWidth': 1.6,
               'advChoMix': 0.35, 'advMonoHz': 120, 'advMbFast': 1,
               # P2 (2026-12-03): peaks over 0 dBFS on notes 33 / 36 / 48 at gates 1/2 - 1 bar (the LFO's top, up to
               # +0.84 dBFS; the leveling phrase stays at -1.2): the soft ceiling of the shipped Dancefloor mids. Under
               # -1.9 dBFS nothing changes (note 29: -170 dB residual), on those notes peaks -0.4 dBFS, RMS <= 0.03 dB
               'masterLimit': 1},
    # A02, recipe: a one-shot wavetable envelope (the sound froze after a beat), centroid std .2-.5: a free-running 1/4
    # wavetable LFO, the same LFO on a resonant cutoff, the FX drive, multiband, wider
    'NF-A02': {'advLfo1Env': 0, 'advLfo1Sync': 3, 'advMod1Amt': 0.45, 'advMod2Src': 1, 'advMod2Amt': 0.6, 'advCutA': 500,
               'advResA': 0.6, 'advFxDrvModel': 1, 'advFxDrv': 10, 'advFxDrvMix': 1, 'advMb': 0.8, 'advWidth': 1.4,
               'advChoMix': 0.3, 'advMbFast': 1},
    # A03, recipe: body .81 / texture .17 / edge 0 / centroid ~300 Hz / std .16 vs NF2 Hit 72 texture .62, edge .17,
    # ~840 Hz, std 1.3, L/R corr .2: a saw carrier (still phase-modulated by B, B by C) in 5-voice unison, a resonant
    # band-pass opened by the filter envelope and a smooth-random 1/16 LFO, the FX drive, multiband, wide above 150 Hz
    'NF-A03': {'advOscAWave': 2, 'advOscAUnison': 5, 'advOscASpread': 1, 'advOscADetune': 0.15, 'advOscARandPhase': 1,
               'advOscAPm': 0.55, 'advOscBPm': 0.35, 'advMod1Amt': 0.35, 'advMod2Amt': 0.25,
               'advFltAType': 3, 'advCutA': 900, 'advResA': 0.5, 'advEnvA': 2,
               'advMod3Src': 1, 'advMod3Dst': 14, 'advMod3Amt': 0.5, 'advLfo1Shape': 6, 'advLfo1Sync': 5,
               'advFxDrvModel': 1, 'advFxDrv': 12, 'advFxDrvMix': 1, 'advFxShapeDrv': 10, 'advFxShapeMix': 0.4,
               'advMb': 1, 'advWidth': 1.6, 'advMonoHz': 150, 'advMbFast': 1,
               # P2 (2026-12-03), working candidate: the 5-voice unison at spread 1 cancelled in mono from note 36 up
               # (L+R -4.5 dB at note 36, -3.6 at 48); spread .7 at the same width 1.6: -2.4 / -2.0 dB. The spread-1
               # version stays in HPDG build/neurofunk-p1/r4_p1 for the A/B (owner's verdict in the full mix)
               'advOscASpread': 0.7},
    # A04, recipe: centroid std .45 / range 1.3 vs NF2 Hit 102 2.6 / 8.4: the band-pass B swept by a triangle every bar,
    # resonant, filter A a band-pass on the same LFO, the FX drive, multiband, wider
    'NF-A04': {'advCutB': 400, 'advResB': 0.6, 'advLfo2Shape': 1, 'advLfo2Sync': 1, 'advMod2Amt': 0.6,
               'advFltAType': 3, 'advCutA': 600, 'advResA': 0.5, 'advMod3Src': 2, 'advMod3Dst': 14, 'advMod3Amt': 0.35,
               'advMod1Amt': 0.6, 'advFxDrvModel': 1, 'advFxDrv': 10, 'advFxDrvMix': 1, 'advMb': 0.8, 'advWidth': 1.5,
               'advChoMix': 0.3, 'advMbFast': 1},
    # B01, recipe: body .49 / texture .49 / std .08 vs NFK Shot 08 / PMIN Wob body .69, texture .02-.08, std .65-1.4:
    # dark (cutoff 150 Hz) opened 6 octaves by a fast filter envelope, a short pitch dive (mod envelope -> pitch, +6 st
    # at the attack), less PM and saw, a lighter shaper
    'NF-B01': {'advCutA': 150, 'advEnvA': 6, 'advFenvD': 150, 'advResA': 0.4, 'advOscAPm': 0.12, 'advOscCLevel': -30,
               'advFxShapeMix': 0.1, 'advMod2Src': 6, 'advMod2Dst': 1, 'advMod2Amt': 0.25, 'advMenvD': 70,
               # P2 (2026-12-03): louder up the keyboard (filter at 150 Hz with key tracking .25): notes 43 / 48 peaked
               # +1.1 / +2.3 dBFS at any velocity; the soft ceiling as on A01: -0.7 / -0.6 dBFS, RMS unchanged
               'masterLimit': 1},
}


def recipes(ids=None, recipe_only=False):
    presets = json.load(open(NF_JSON, encoding='utf-8'))['presets']
    out = []
    for p in presets:
        if ids is not None and p['id'] not in ids:
            continue
        kind = {'sub': 'sub', 'body': 'mid', 'reply': 'stab', 'accent_only': 'stab'}[p['role']]
        phrase = NF_SUB_PHRASE if kind == 'sub' else NF_REPLY_PHRASE if kind == 'stab' else NF_MID_PHRASE
        row = nf_row(p['settings'])
        if not recipe_only:
            row.update(OVERRIDES.get(p['id'], {}))
        out.append((p['name'], p['id'], phrase, kind, row))
    return out


SUB_LEVEL_REFS = ['Dancefloor - Sub Clean', 'Dancefloor - Sub Warm', 'Dancefloor - Sub Heavy', 'Dancefloor - Sub Harmonic',
                  'Jump-Up - Sub Pure']


def main():
    a = sys.argv[1:]
    exe, work = a[0], a[1]
    ids = a[a.index('--ids') + 1].split(',') if '--ids' in a else CORE
    recipe_only = '--recipe-only' in a
    items = recipes(ids, recipe_only)
    bank = DP.bank_rows()
    refs = [(n, bank[n], NF_SUB_PHRASE) for n in SUB_LEVEL_REFS if n in bank]
    DP.render(exe, os.path.join(work, 'ref'), refs, BPM)
    sub_target = float(np.median([DP.measure(os.path.join(work, 'ref', n + '.wav'), DP.parse_phrase(p), BPM, HELD, 'sub')['rms']
                                  for n, _, p in refs]))
    target = {'sub': sub_target, 'mid': sub_target - 3.0, 'stab': sub_target - 2.0}
    post = lambda kind: kind in ('mid', 'stab')
    level = lambda s, kind, g: dict(s, gainDb=0, advFxOut=round(s.get('advFxOut', 0) + g, 3)) if post(kind) else dict(s, gainDb=g)
    DP.render(exe, os.path.join(work, 'raw'), [(n, DP.kv(level(s, k, 0)), p) for n, _, p, k, s in items], BPM)
    gains = {}
    for n, rid, p, kind, s in items:
        m = DP.measure(os.path.join(work, 'raw', n + '.wav'), DP.parse_phrase(p), BPM, HELD, kind)
        g = target[kind] - m['rms']
        if m['peak'] + g > -1.2:
            g = -1.2 - m['peak']
        gains[n] = round(g, 3)
    for attempt in range(5):
        final = [(n, DP.kv(level(s, k, gains[n])), p) for n, _, p, k, s in items]
        DP.render(exe, os.path.join(work, 'final'), final, BPM)
        hot = []
        for n, rid, p, kind, s in items:
            pk = DP.measure(os.path.join(work, 'final', n + '.wav'), DP.parse_phrase(p), BPM, HELD, kind)['peak']
            if pk > -1.0:
                hot.append(rid)
                gains[n] = round(gains[n] - (pk + 1.2) - (3.0 if pk > -0.05 else 0.0), 3)
        if not hot or attempt == 4:
            break
    report = {'target_rms': target, 'recipe_only': recipe_only, 'presets': []}
    for (n, rid, p, kind, s), (_, row, _) in zip(items, final):
        m = DP.measure(os.path.join(work, 'final', n + '.wav'), DP.parse_phrase(p), BPM, HELD, kind)
        report['presets'].append({'id': rid, 'name': n, 'kind': kind, 'gain': gains[n], 'row': row, 'phrase': p,
                                  'verdict': DP.verdict(m, kind),
                                  **{k: (round(v, 3) if isinstance(v, float) else v) for k, v in m.items() if k != 'profile'},
                                  'profile': m['profile']})
        print(f'{rid}\t{n}\t{kind}\tgain {gains[n]}\trms {m["rms"]:.2f}\tpeak {m["peak"]:.2f}\tmid_db {m["mid_db"]:.1f}\t'
              f'f0c {m["f0_cents_max"]:.1f}\tbeat {m["beat_db"]:.2f}\thold {m["hold_db"]:.2f}\t{DP.verdict(m, kind)}')
    json.dump(report, open(os.path.join(work, 'neurofunk_report.json'), 'w', encoding='utf-8'), indent=1, default=float)
    if '--write' in a:
        names = {n for n, *_ in items}
        keep = [l for l in open(DP.LATER, encoding='utf-8').read().splitlines() if not any(f'"{n}"' in l for n in names)]
        keep += [f'{{ "DnB", "{n}", "{row}" }},' for n, _, row in [(f[0], None, f[1]) for f in final]]
        open(DP.LATER, 'w', encoding='utf-8', newline='\n').write('\n'.join(keep) + '\n')
        print('written:', DP.LATER)


if __name__ == '__main__':
    main()
