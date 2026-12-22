"""Three Dusty basses made from the maintainer's one-shots (2026-12-22): BB49 - BB51.

Usage: python tools/boombap_dusty_additions.py <folder with the wavs> [--exe HPDG_Bass808Snapshot.exe] [--work dir]
The same path as tools/boombap_owner_bank.py: clean (mono, DC, rumble, 1.5 ms edges, 0.38 s), the native --owner-make
patch (real attack, then one clean cycle of the same sample, plus its Draw Wave), phase alignment of the two layers,
level -16 dBFS RMS at C2 with the peak under -2 dBFS, and a final render.
Writes <work>/patches/BBnn.hpbass and <work>/report.json; copying them into Source/Bass808/Factory is a separate step.
"""
import argparse
import json
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfiltfilt

import boombap_owner_bank as bank

COMMON = ('advOscAOct=0 advOscASemi=0 advOscAFine=0 advOscAUnison=1 advOscAPhase=0 advOscARandPhase=0 advMonoHz=180 '
          'advAmpD=260 advAmpS=1 lowCutHz=0 masterSubHz=18 masterWidth=80 masterFreqHz=300 advKeyA=0.8 '
          'advFxDrvModel=2 advFxDrv=2 advFxDrvMix=0.1 ')
ROWS = [
    dict(id='BB49', name='Dusty - Wood Upright', file='korg-triton-acoustic_C.wav', c=65.40639, rootMidi=36,
         settings=COMMON + 'advAmpA=2 advAmpR=60 advCutA=2200'),
    dict(id='BB50', name='Dusty - Road Finger', file='road-bass-guitar_C.wav', c=32.703196, rootMidi=24,
         settings=COMMON + 'advAmpA=2 advAmpR=60 advCutA=2200'),
    dict(id='BB51', name='Dusty - Eternity', file='eternity_C.wav', c=32.703196, rootMidi=24,
         settings=COMMON + 'advAmpA=3 advAmpR=70 advCutA=1600'),
]


def measured_root(x, sr, near):
    """The fundamental within +-40 cents of `near` that the first eight harmonics of 0.10 .. 0.38 s agree on."""
    y = x[int(.10 * sr):int(.38 * sr)]
    y = y * np.hanning(len(y))
    t = np.arange(len(y)) / sr
    cents = np.arange(-40, 40.5, .5)
    h = np.arange(1, 9)
    score = [np.sum(np.abs(np.exp(-2j * np.pi * h[:, None] * near * 2 ** (c / 1200) * t) @ y)) for c in cents]
    c = float(cents[int(np.argmax(score))])
    return near * 2 ** (c / 1200), c


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('source', type=Path)
    p.add_argument('--exe', type=Path, default=bank.DEFAULT_EXE)
    p.add_argument('--work', type=Path, default=bank.ROOT / 'build/boombap-dusty-2026-12-22')
    a = p.parse_args()
    work = bank.WORK = a.work.resolve()
    (work / 'cleaned').mkdir(parents=True, exist_ok=True)
    rows = []
    for r in ROWS:
        x, sr = sf.read(a.source / r['file'], always_2d=True)
        x = x.mean(axis=1)
        x = sosfiltfilt(butter(2, 22, 'highpass', fs=sr, output='sos'), x - x.mean())
        root, cents = measured_root(x, sr, r['c'])
        x = x[:int(.38 * sr)]
        n = int(.0015 * sr)
        x[:n] *= np.sin(np.linspace(0, np.pi / 2, n)) ** 2
        x[-n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2
        dst = work / 'cleaned' / (r['id'] + '.wav')
        sf.write(dst, x / np.abs(x).max() * .9, sr, subtype='PCM_24')
        rows.append(dict(r, source=str(dst), rootHz=root, cents=cents, sampleName=r['name'].split(' - ')[1]))
    (work / 'manifest.json').write_text(json.dumps(rows, indent=2), encoding='utf-8')
    bank.make(a.exe)
    bank.renders(a.exe, 'ab', True)
    bank.align()
    bank.renders(a.exe)
    bank.level()
    bank.renders(a.exe, 'final')
    bank.renders(a.exe, 'ab', True)
    report = []
    for r in rows:
        x, sr = sf.read(work / 'final' / (r['id'] + '.wav'), always_2d=True)
        s = [sf.read(work / 'ab' / f'{r["id"]}_{k}.wav', always_2d=True)[0][int(.3 * sr):int(.6 * sr)].mean(axis=1)
             for k in ('synth', 'sample')]
        body = x[int(.1 * sr):int(.65 * sr)]
        _, off = measured_root(x.mean(axis=1), sr, 65.40639)
        report.append(dict(id=r['id'], name=r['name'], source_cents=r['cents'], played_cents_at_C2=off,
                           rms_db=float(20 * np.log10(np.sqrt((body ** 2).mean()))),
                           peak_db=float(20 * np.log10(np.abs(x).max())),
                           layer_correlation=float(np.corrcoef(*s)[0, 1]), dc=float(x.mean())))
    (work / 'report.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps(report, indent=1))


if __name__ == '__main__':
    main()
