"""Techno Driving bass bank (the Driving Techno plan, P1, 2026-12-16): the plan's ten recipes as HPDG 808 Advanced presets,
their body raised from the plan's starting values to the references' median .. upper quartile (they came out nearly pure subs).

usage: python -I tools/techno_driving_bank.py <HPDG_Bass808Snapshot.exe> <work folder> [--write <repo> ...]

Renders every preset through the plug-in (--adv-artic, 48 kHz) on the line of its role at 132 BPM, next to the older
Driving presets (TC01-TC04) on the same MIDI; levels each to -14 dB RMS on that line with the peak under -1 dBFS;
checks NaN, DC, mono, tail, gates and the spectrum against the bass loops of the techno reference packs (REF, medians
of 140 loops, dB of the whole per band). --write puts the rows at the end of BassFactoryPresetsLater.inc.
"""
import re, subprocess, sys
from pathlib import Path
import numpy as np, soundfile as sf
from scipy.signal import welch

HERE = Path(__file__).resolve().parents[1]
BANDS = [(30, 60), (60, 100), (100, 200), (200, 400), (400, 1000), (1000, 3000), (3000, 10000)]
REF_MED = [-1, -8.5, -13.5, -23, -34, -51, -68]; REF_P75 = [-.4, -6, -10.5, -18.5, -26, -42, -59]
BASE = dict(advEngine=1, mode=0, glideMs=35, tuneSemitones=0, velocity=.35, busFilter=0, masterLimit=0, advSubOn=1, advSubWave=0,
            advSubOct=0, advSubLevel=-9, advSubWarm=0, advSubH3=0, advSubH5=0, advNoise=-60, advOscAOn=0, advOscBOn=0, advOscCOn=0,
            advFltAType=1, advCutA=500, advResA=.1, advKeyA=.2, advEnvA=0, advDrive=0, advFltBOn=0, advAmpA=4, advAmpD=120, advAmpS=.95,
            advAmpR=20, advFenvA=2, advFenvD=100, advFenvS=0, advFenvR=30, advFxDrvModel=0, advFxDrv=0, advFxDrvMix=0, advMb=0,
            advChoMix=0, advWidth=0, advMonoHz=120, advMidLevel=0, lowCutHz=0)
TRI, SAW, PULSE = 1, 2, 4
def osc(wave, level, **k):
    return dict(advOscAOn=1, advOscAWave=wave, advOscAOct=0, advOscALevel=level, advOscARandPhase=0, advOscAUnison=1, advOscADetune=0, advOscASpread=0, **k)
# name, role, the plan's recipe. Later keys win.
BANK = [
 ('Driving - Pure Sub', 'foundation', {}),
 ('Driving - Harmonic Roll', 'rolling', dict(advSubH3=.26, advSubH5=.07, advSubWarm=.15, advAmpA=3, advAmpD=95, advAmpS=.72, advAmpR=18)),
 ('Driving - Analog Offbeat', 'offbeat', dict(osc(TRI, -8, advOscAShape=.12), advCutA=620, advEnvA=.9, advDrive=4, advAmpD=160, advAmpS=.7, advAmpR=24, advFenvD=95, lowCutHz=75)),
 ('Driving - Tight Roll', 'rolling', dict(osc(TRI, -11), advSubH3=.1, advCutA=700, advEnvA=.8, advAmpA=2, advAmpD=65, advAmpS=.46, advAmpR=12, advFenvA=1, advFenvD=55, advFenvR=20, lowCutHz=85)),
 ('Driving - Driving Saw', 'rolling', dict(osc(SAW, -13), advCutA=420, advResA=.18, advEnvA=1.3, advDrive=4, advAmpA=3, advAmpD=100, advAmpS=.66, advAmpR=18, advFenvA=1, advFenvD=75, advFenvR=25, advFxShape=1, advFxShapeDrv=3, advFxShapeMix=.12, lowCutHz=90)),
 ('Driving - Dark Pulse', 'pulse', dict(osc(PULSE, -13, advOscAShape=.42), advCutA=340, advResA=.16, advEnvA=.4, advAmpA=6, advAmpD=220, advAmpS=.82, advAmpR=32, advFenvA=3, advFenvD=140, advFenvR=40, lowCutHz=80)),
 ('Driving - Rubber Pulse', 'offbeat', dict(osc(PULSE, -18, advOscAShape=.4), advCutA=520, advEnvA=.8, advDrive=3, advAmpA=3, advAmpD=110, advAmpS=.55, advAmpR=18, advFenvD=85, advFenvR=25, advLfo1Sync=2, advLfo1Retrig=0, advMod1Src=1, advMod1Dst=8, advMod1Amt=.12, lowCutHz=85)),
 ('Driving - Warm Legato', 'pulse', dict(osc(TRI, -5, advOscAShape=.1), mode=1, advSubH3=.12, advCutA=560, advEnvA=.5, advAmpA=5, advAmpD=210, advAmpS=.83, advAmpR=30, lowCutHz=80)),
 ('Driving - Texture Body', 'offbeat', dict(osc(SAW, -16), advOscAUnison=3, advOscADetune=.12, advOscASpread=.2, advOscARandPhase=1, advCutA=650, advResA=.13, advEnvA=.55, advDrive=3, advAmpD=170, advAmpS=.75, advAmpR=24, advLfo1Sync=1, advLfo1Retrig=0, advMod1Src=1, advMod1Dst=14, advMod1Amt=.045, advWidth=.45, advMonoHz=160, lowCutHz=100)),
 ('Driving - Subless Support', 'guide', dict(osc(TRI, -3, advOscAShape=.25), advSubOn=0, advMidLevel=4, advCutA=1000, advEnvA=0, advDrive=8, advAmpA=5, advAmpD=130, advAmpS=.64, advAmpR=24, lowCutHz=100)),
]
# 16ths of one bar per role; gate in 16ths. 132 BPM: a 16th is 113.6 ms.
LINES = {'rolling': ([1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15], .8), 'offbeat': ([2, 6, 10, 14], 1.6), 'guide': ([2, 6, 10, 14], 1.6),
         'pulse': ([2, 10], 4.5), 'foundation': ([1, 2, 5, 6, 9, 10, 13, 14], 1.0)}
def events(role, note, vel=104):
    s, g = LINES[role]; return ' '.join(f'n:{note}:{(b * 16 + x) / 4:g}:{g / 4:g}:{vel}' for b in range(2) for x in s)
def row(d): return ' '.join(f'{k}={v:g}' for k, v in d.items())
def db(x): return 20 * np.log10(max(1e-9, x))
def bands(x, sr):
    f, p = welch(x, sr, nperseg=16384); e = np.array([p[(f >= a) & (f < b)].sum() for a, b in BANDS]); return 10 * np.log10(e / e.sum() + 1e-9)
def render(exe, work, specs):
    specs = [s.replace(' | ', '|') for s in specs]; (work / 'spec.txt').write_text('\n'.join(specs) + '\n', encoding='utf-8'); out = work / 'out'
    subprocess.run([str(exe), '--adv-artic', str(work / 'spec.txt'), str(out)], check=True, stdout=subprocess.DEVNULL)
    t = {}
    for l in (out / 'artic.tsv').read_text(encoding='utf-8').splitlines()[1:]: c = l.split('\t'); t[c[0]] = dict(nan=int(c[3]), inf=int(c[4]), peak=float(c[5]), dc=max(abs(float(c[6])), abs(float(c[7]))), tail=float(c[8]))
    return t, lambda n: sf.read(out / (n + '.wav'), always_2d=True)

def main():
    exe, work = Path(sys.argv[1]), Path(sys.argv[2]); work.mkdir(parents=True, exist_ok=True)
    old = [(f'TC0{i}', r) for i in range(1, 5) for r in ('rolling', 'offbeat')]
    specs = [f'N{i:02d} | {row({**BASE, **d})} | {events(r, 33)} | 48000:512 | 132' for i, (_, r, d) in enumerate(BANK)]
    specs += [f'{n}_{r} | @{HERE.as_posix()}/Source/Bass808/Factory/Techno/{n}.hpbass | {events(r, 33)} | 48000:512 | 132' for n, r in old]
    t, wav = render(exe, work, specs); final = []
    bar = int(48000 * 60 / 132 * 4)
    def stats(n):
        x, sr = wav(n); x = x[:2 * bar]; m = x.mean(1); side = (x[:, 0] - x[:, 1]) / 2
        return db(np.sqrt((x ** 2).mean())), t[n]['peak'], bands(m, sr), db(np.sqrt((side ** 2).mean())) - db(np.sqrt((m ** 2).mean()))
    def show(label, n):
        r, p, b, w = stats(n); over = sum(max(0, x - y) for x, y in zip(b[2:], REF_P75[2:]))
        print(f'{label:28} rms {r:6.1f} peak {p:6.1f} side {w:6.1f} dc {t[n]["dc"]:.5f} tail {1000 * t[n]["tail"]:4.0f} ms | ' + ' '.join(f'{x:6.1f}' for x in b) + f' | over p75 {over:5.1f}')
    print(f'{"reference median":28} {"":58} | ' + ' '.join(f'{x:6.1f}' for x in REF_MED)); print(f'{"reference p75":28} {"":58} | ' + ' '.join(f'{x:6.1f}' for x in REF_P75))
    for n, r in old: show(f'old {n} {r}', f'{n}_{r}')
    for i, (name, role, d) in enumerate(BANK):
        r, p, _, _ = stats(f'N{i:02d}'); g = min((-23 if role == 'guide' else -14) - r, -1.5 - p, 24); final.append({**BASE, **d, 'gainDb': round(g, 2)})
    # the levelled bank: the role line, every note of the register, and the gate / tempo / velocity grid
    specs = [f'N{i:02d} | {row(d)} | {events(BANK[i][1], 33)} | 48000:512 | 132' for i, d in enumerate(final)]
    grid = [(i, n, g, v, sr) for i in range(len(final)) for n in (28, 33, 36, 40, 43) for g in (45, 90, 230, 900) for v in (65, 120) for sr in (44100, 96000)]
    specs += [f'G{i:02d}_{n}_{g}_{v}_{sr} | {row(final[i])} | n:{n}:0:{g * .0022:.4f}:{v} | {sr}:64,1024 | 132' for i, n, g, v, sr in grid]
    t, wav = render(exe, work, specs); ok = True; print()
    for i, (name, role, _) in enumerate(BANK): show(f'{name[10:]} ({role})', f'N{i:02d}')
    for i, (name, role, _) in enumerate(BANK):
        G = [(k, t['G%02d_%d_%d_%d_%d' % k]) for k in grid if k[0] == i]
        peaks = [s['peak'] for k, s in G]; short = [s['peak'] for k, s in G if k[2] == 45 and k[3] == 120]; lng = [s['peak'] for k, s in G if k[2] == 900 and k[3] == 120]
        steps = []
        for k, _ in G:
            if k[2] == 900 and k[4] == 44100 and k[3] == 120:
                x, sr = wav('G%02d_%d_%d_%d_%d' % k); d = np.abs(np.diff(x[:, 0])); steps.append(d.max() / (np.abs(x[:, 0]).max() + 1e-9))
        bad = any(s['nan'] or s['inf'] or s['peak'] > -.5 or (k[2] == 900 and s['dc'] > .004) or s['tail'] < 0 for k, s in G); ok &= not bad
        print(f'{name:28} gain {final[i]["gainDb"]:6.2f} grid peak {min(peaks):6.1f}..{max(peaks):5.1f} | 45 ms vs 900 ms {np.mean(short) - np.mean(lng):5.1f} dB | note spread {np.ptp(lng):4.1f} dB | max step/peak {max(steps):.3f} | {"FAIL" if bad else "ok"}')
    rows = ''.join(f'{{ "Techno", "{n}", "{row(d)}" }},\n' for (n, _, _), d in zip(BANK, final))
    if '--write' in sys.argv and ok:
        for repo in sys.argv[sys.argv.index('--write') + 1:]:
            p = Path(repo) / 'Source/Bass808/BassFactoryPresetsLater.inc'; raw = p.read_bytes().decode(); nl = '\r\n' if '\r\n' in raw else '\n'
            raw = re.sub(r'\{ "Techno", "Driving - [^\n]*\n', '', raw); p.write_bytes((raw.rstrip() + nl + rows.replace('\n', nl)).encode()); print('wrote', p)
    return 0 if ok else 1
if __name__ == '__main__': sys.exit(main())
