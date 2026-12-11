"""Techno bass bank from Serum 1 presets (owner, 2026-12-11: "rebuild the Techno presets from our Serum presets").

usage:
  python -I tools/techno_serum_bank.py convert <out folder> <serum .fxp or folder> ...
      tools/serum_to_hpdg808.py's conversion, plus what a techno bass is made of and the plain converter drops:
      - the oscillator's real wavetable frame instead of a saw: the factory table from
        Documents/Xfer/Serum Presets/Tables (by file name), or the user table the .fxp carries after its parameter
        block (a second zlib stream of 2048-sample float frames); the frame at the oscillator's WT position, resampled
        to HPDG808's 512-point Draw Wave, DC-free, peak 0.98, read by Advanced OSC A (advDrawA). When only OSC B has
        a table the two oscillators swap (HPDG808 has one Draw Wave, on OSC A);
      - Serum's Distortion -> the voice's FX drive (not the master: HPDG's Sub808 lane plays the voice alone);
      - the low end mono below 120 Hz, the limiter on.
      Writes <out>/<name>.hpbass and <out>/bank-report.json (per preset: table, frame, notes).
  python -I tools/techno_serum_bank.py render <folder of .hpbass> <snapshot exe> [bpm]
      Renders each preset on a techno line (offbeat 8ths, a 16th roll, a long note; A1) with
      HPDG_Bass808Snapshot --adv-render and prints its measures (level, bands, side, correlation).
  python -I tools/techno_serum_bank.py install <bank.json> <HPDG808 root>
      Writes Source/Bass808/Factory/Techno/TCnn.hpbass from the chosen presets (bank.json: list of
      {"slot", "name", "source", "gainDb"}), levelled to the saved gain.
"""
import json
import math
import os
import re
import subprocess
import sys
import types
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path

import numpy as np
from scipy.signal import resample

sys.path.insert(0, str(Path(__file__).resolve().parent))
import serum_to_hpdg808 as s2h  # noqa: E402

TABLES = Path(os.path.expanduser('~')) / 'Documents' / 'Xfer' / 'Serum Presets' / 'Tables'
DRAW_SIZE = 512
FRAME = 2048
TECHNO_PHRASE = ' '.join([f'33:{b + 0.5}:0.4' for b in range(4)] + [f'33:{4 + i * 0.25}:0.2' for i in range(8)]
                         + ['36:6.5:0.4', '31:7.5:0.4', '33:8:3'])
JUCE_B64 = '.ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+'


def juce_base64(data: bytes) -> str:
    """juce::MemoryBlock::toBase64Encoding: "<size>." then 6-bit groups read LSB-first across the bytes."""
    bits = int.from_bytes(data, 'little')
    chars = ((len(data) * 8) + 5) // 6
    return f'{len(data)}.' + ''.join(JUCE_B64[(bits >> (6 * i)) & 63] for i in range(chars))


def table_file(name):
    stem = Path(name.replace('\\', '/')).name
    if not stem:
        return None
    for path in TABLES.rglob('*.wav'):
        if path.name.casefold() == stem.casefold():
            return path
    return None


def read_wav_frames(path):
    import soundfile as sf
    y, _ = sf.read(str(path), dtype='float32', always_2d=True)
    y = y[:, 0]
    n = len(y) // FRAME
    return y[:n * FRAME].reshape(n, FRAME) if n else None


def embedded_frames(fxp):
    data = fxp.read_bytes()
    z = zlib.decompressobj()
    z.decompress(data[60:])
    rest = z.unused_data
    if len(rest) < 64:
        return None
    try:
        raw = zlib.decompress(rest)
    except zlib.error:
        z2 = zlib.decompressobj()
        raw = z2.decompress(rest)
    f = np.frombuffer(raw[:len(raw) // 4 * 4], dtype='<f4')
    n = len(f) // FRAME
    return f[:n * FRAME].reshape(n, FRAME) if n else None


SERUM_CUTOFF_OCT = math.log2(22050 / 8)  # Serum's cutoff knob spans 8 Hz .. 22.05 kHz exponentially


def cutoff_routes(fxp):
    """Serum 1 matrix slots aimed at Filter 1 cutoff (parameter 45): [(source, amount in cutoff-knob units)]."""
    import struct
    data = fxp.read_bytes()
    raw = zlib.decompressobj().decompress(data[60:])
    routes = []
    for slot in range(32):
        marker = bytes((0x80, slot, 0xFF))
        at = slot * 40 + 33 if slot < 16 else raw.find(marker, 0x3C08)
        if at < 0 or raw[at:at + 3] != marker:
            continue
        offset = at - 33
        amount, scale = struct.unpack_from('<ff', raw, offset + 4)
        src, aux = struct.unpack_from('<HH', raw, offset + 20)
        dest = struct.unpack_from('<H', raw, offset + 26)[0]
        if dest == 45 and src and math.isfinite(amount) and abs(amount) > 1e-4 and not aux:
            routes.append((src, amount * min(1.0, max(0.0, scale if math.isfinite(scale) else 1.0))))
    return routes


def draw_points(frame):
    x = resample(frame.astype(np.float64), DRAW_SIZE)  # band-limited (FFT) to 512 points
    x -= x.mean()
    peak = np.abs(x).max()
    if peak < 1e-4:
        return None
    return (x * 0.98 / peak).astype('<f4')


def convert(out, sources):
    out.mkdir(parents=True, exist_ok=True)
    report = []
    files = []
    for s in sources:
        s = Path(s)
        files += sorted(s.glob('*.fxp')) if s.is_dir() else [s]
    for fxp in files:
        row = {'source': str(fxp), 'name': fxp.stem}
        tables = []
        original = s2h.Patch.wave

        def wave(self, table, frame, letter, default, _orig=original):
            tables.append((letter, table, frame))
            return _orig(self, table, frame, letter, default)
        s2h.Patch.wave = wave
        try:
            patch = s2h.read_serum1(fxp.read_bytes(), fxp.stem)
        except Exception as exc:  # noqa: BLE001
            row['error'] = str(exc)
            report.append(row)
            continue
        finally:
            s2h.Patch.wave = original
        st = patch.settings
        notes = [n for n in patch.notes if 'replaced with saw' not in n]
        # oscillators whose table is neither Basic Shapes nor a named basic wave, and that sound
        custom = [(l, t, f) for l, t, f in tables
                  if t and Path(t.replace('\\', '/')).stem.casefold() not in ('basic shapes', 'default shapes', '', *s2h.NAMED_WAVES)
                  and st.get(f'advOsc{l}On')]
        draw = None
        if custom:
            letter, table, frame = custom[0]
            pos = (frame - 1) / 6  # read_serum1 passes 1 + WT position x 6
            path = table_file(table)
            frames = read_wav_frames(path) if path else None
            origin = str(path) if path else None
            if frames is None:
                frames = embedded_frames(fxp)
                origin = 'embedded in the .fxp' if frames is not None else None
            if frames is not None:
                index = int(round(pos * (len(frames) - 1)))
                draw = draw_points(frames[index])
                row.update(table=table, tableSource=origin, frame=index, frames=len(frames))
            if draw is None:
                notes.append(f'Oscillator {letter}: wavetable {table!r} not found; saw kept')
            elif letter == 'B':
                a = {k: v for k, v in st.items() if k.startswith('advOscA')}
                b = {k: v for k, v in st.items() if k.startswith('advOscB')}
                for k in list(a) + list(b):
                    del st[k]
                st.update({'advOscA' + k[7:]: v for k, v in b.items()})
                st.update({'advOscB' + k[7:]: v for k, v in a.items()})
                notes.append('Oscillators A and B swapped: the wavetable oscillator reads the Draw Wave on A')
            for l, t, _ in custom[1:]:
                notes.append(f'Oscillator {l}: wavetable {t!r} played as a saw (HPDG808 has one Draw Wave)')
        if draw is not None:
            st.update(advDrawA=1, oscADraw=1)
        if any('Distortion effect omitted' in n for n in patch.notes):
            st.update(advFxDrvModel=1, advFxDrv=8, advFxDrvMix=0.6)
            notes = [n for n in notes if 'Distortion effect omitted' not in n]
            notes.append('Distortion -> FX Drive Classic 8 dB, mix 0.6 (amount not read from Serum)')
        # the cutoff envelope (Serum Env 1-3 -> Filter 1 cutoff): what opens an acid / techno bass; HPDG808's
        # filter A has one envelope (advFenv, Env A in octaves), so the strongest envelope route drives it
        env = [(src, amt) for src, amt in cutoff_routes(fxp) if src in (2, 3, 4)]
        if env and st.get('advFltAType') is not None:
            src, amt = max(env, key=lambda r: abs(r[1]))
            if src != 3:  # Env 1 (amp) or Env 3 (mod) shapes the filter envelope instead of Env 2
                pre = 'advAmp' if src == 2 else 'advMenv'
                for k in 'ADSR':
                    if pre + k in st:
                        st['advFenv' + k] = st[pre + k]
            st['advEnvA'] = max(-6.0, min(6.0, amt * SERUM_CUTOFF_OCT))
            notes.append(f'Env {src - 1} -> cutoff ({amt:+.3f}) as Filter A Env {st["advEnvA"]:+.2f} oct')
            notes = [n for n in notes if not (n.startswith('Matrix') and 'destination 45' in n)] + \
                [n for n in notes if n.startswith('Matrix') and 'destination 45' in n][1:]
        st.update(advMonoHz=120, masterLimit=1)
        root = ET.Element('HPDG808Preset', name=patch.name, version='1')
        node = ET.SubElement(root, 'BassSettings', {k: f'{v:.8g}' for k, v in st.items()})
        if draw is not None:
            ET.SubElement(node, 'DrawWave', points=juce_base64(draw.tobytes()))
        target = out / f'{fxp.stem}.hpbass'
        target.write_bytes(ET.tostring(root, encoding='utf-8', xml_declaration=True))
        row.update(target=str(target), notes=notes, draw=draw is not None)
        report.append(row)
        print(f'{fxp.stem[:40]:40} draw={"yes" if draw is not None else "no ":3} {row.get("tableSource", "")[-40:]}')
    (out / 'bank-report.json').write_text(json.dumps(report, indent=1), encoding='utf-8')


def render(folder, exe, bpm):
    folder = Path(folder)
    spec = folder / 'render-spec.txt'
    presets = sorted(folder.glob('*.hpbass'))
    spec.write_text('\n'.join(f'{p.stem.replace("|", " ")}|@{p}|{TECHNO_PHRASE}' for p in presets) + '\n', encoding='utf-8')
    res = subprocess.run([exe, '--adv-render', str(spec), str(folder / 'renders'), str(bpm)], capture_output=True, text=True)
    sys.stdout.write(res.stdout[-200:] + res.stderr[-2000:])
    table = folder / 'renders' / 'measures.tsv'
    for cand in (folder / 'renders').glob('*.tsv'):
        table = cand
    print(table.read_text(encoding='utf-8') if table.exists() else 'no table')


def install(bank_json, root):
    bank = json.loads(Path(bank_json).read_text(encoding='utf-8'))
    dest = Path(root) / 'Source' / 'Bass808' / 'Factory' / 'Techno'
    dest.mkdir(parents=True, exist_ok=True)
    for item in bank:
        item['gainDb'] = item.get('gainWanted', item['gainDb'])
        tree = ET.parse(item['source'])
        r = tree.getroot()
        r.set('name', item['name'])
        st = r.find('BassSettings')
        gain = item['gainDb']
        if gain > 6:  # the output gain stops at +6 dB: the rest goes to the voice's FX Output
            st.set('advFxOut', f"{float(st.get('advFxOut', 0)) + gain - 6:.4f}")
            gain = 6
        st.set('gainDb', f"{gain:.4f}")
        tree.write(dest / f"TC{item['slot']:02d}.hpbass", encoding='utf-8', xml_declaration=True)
        print('TC%02d' % item['slot'], item['name'])


if __name__ == '__main__':
    cmd, args = sys.argv[1], sys.argv[2:]
    if cmd == 'convert':
        convert(Path(args[0]), args[1:])
    elif cmd == 'render':
        render(args[0], args[1], float(args[2]) if len(args) > 2 else 128.0)
    elif cmd == 'install':
        install(args[0], args[1])
