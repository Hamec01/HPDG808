"""Convert Serum 1/2 bass patches into editable HPDG808 Advanced presets."""
import argparse
from dataclasses import dataclass, field
import json
import math
import os
from pathlib import Path
import struct
import sys
import tempfile
import xml.etree.ElementTree as ET
import zlib


MAX_BYTES = 64 * 1024 * 1024
HEADROOM_DB = 6
EXTENSIONS = {".fxp", ".serumpreset"}
BASIC_SHAPES = (0, 2, 1, 3, 4, 4, 3)  # Serum Basic Shapes, in frame order.
NAMED_WAVES = {"sin": 0, "sine": 0, "triangle": 1, "saw": 2, "square": 3, "pulse": 4}
SERUM1_FILTERS = {1: 0, 3: 1, 5: 0, 7: 1, 9: 2, 12: 3}
SERUM2_FILTERS = {"MgL12": 0, "MgL24": 1, "L12": 0, "L24": 1, "H12": 2, "B12": 3}
ENV_SOURCES = {2: 7, 3: 5, 4: 6}  # Serum Env 1–3 to HPDG808 Amp, Filter, Mod.
SERUM1_PITCH = {3: (2, 96), 4: (2, 24), 5: (2, 2), 10: (2, 128),
                16: (3, 96), 17: (3, 24), 18: (3, 2), 23: (3, 128), 80: (1, 128)}
SERUM2_PITCH = {"kParamOctave": 96, "kParamPitch": 24, "kParamFine": 2, "kParamCoarsePit": 128}


def clamp(value, lo, hi):
    return min(hi, max(lo, value))


def number(params, key, default=0.0):
    value = params.get(key, default)
    if type(value) not in (int, float, bool) or not math.isfinite(value):
        raise ValueError(f"{key} must be a finite number")
    return value


def module(parent, key):
    value = parent.get(key, {})
    if not isinstance(value, dict):
        raise ValueError(f"{key} must be a map")
    return value


def plain(obj):
    return {} if obj.get("plainParams") in (None, "default") else module(obj, "plainParams")


def gain_db(amplitude):
    return 20 * math.log10(max(amplitude, 0.001))


def filter_hz(position):
    return 8 * (22050 / 8) ** clamp(position, 0, 1)


@dataclass
class Patch:
    name: str
    version: int
    settings: dict = field(default_factory=lambda: {"advEngine": 1, "advCutA": 20000, "mode": 0, "masterLimit": 1})
    notes: list = field(default_factory=list)
    routes: int = 0

    def put(self, key, value, lo, hi):
        bounded = clamp(value, lo, hi)
        if bounded != value:
            self.notes.append(f"{key}: {value:.4g} clamped to {bounded:.4g}")
        self.settings[key] = bounded

    def oscillator(self, letter, wave, octave, semi, fine, level, pan, unison, detune, phase, random, spread=1):
        if level <= 0:
            self.notes.append(f"Oscillator {letter} at zero level omitted")
            return
        prefix = f"advOsc{letter}"
        self.settings.update({prefix + "On": 1, prefix + "Wave": wave, prefix + "RandPhase": int(random > 0)})
        for key, value, lo, hi in (
            ("Oct", octave, -3, 3), ("Semi", semi, -24, 24), ("Fine", fine, -100, 100),
            ("Level", gain_db(level), -60, 6), ("Pan", pan, -1, 1), ("Unison", unison, 1, 7),
            ("Detune", detune, 0, 1), ("Phase", phase % 1, 0, 1), ("Spread", spread, 0, 1),
        ):
            self.put(prefix + key, value, lo, hi)
        if unison > 1:
            self.notes.append(f"Oscillator {letter}: unison spacing and blend approximated")
        if 0 < random < 1:
            self.notes.append(f"Oscillator {letter}: partial phase randomization becomes on/off")

    def envelope(self, index, attack, hold, decay, sustain, release, bends):
        prefix = ("advAmp", "advFenv", "advMenv")[index]
        for key, value, lo, hi in (
            ("A", attack, 0.1, 5000), ("D", decay, 1, 10000), ("S", sustain, 0, 1), ("R", release, 1, 10000),
        ):
            self.put(prefix + key, value, lo, hi)
        if hold > 0.1 or bends:
            self.notes.append(f"Env {index + 1}: hold or custom curves omitted")

    def sub(self, wave, octave, level):
        if level <= 0:
            return
        self.settings.update(advSubOn=1, advSubWave=int(wave == 1))
        self.put("advSubOct", octave, -2, 0)
        self.put("advSubLevel", gain_db(level), -60, 6)
        if wave not in (0, 1):
            self.notes.append("Sub oscillator waveform approximated with sine")

    def filter(self, mode, cutoff, resonance, drive, keytrack=0):
        self.settings["advFltAType"] = mode
        for key, value, lo, hi in (
            ("advCutA", filter_hz(cutoff), 20, 20000), ("advResA", resonance, 0, 1),
            ("advDrive", drive, 0, 36), ("advKeyA", keytrack, 0, 1),
        ):
            self.put(key, value, lo, hi)

    def global_params(self, master, glide, mono, legato):
        self.put("gainDb", gain_db(master / 0.7) - HEADROOM_DB, -24, 6)
        self.put("glideMs", glide, 0, 500)
        self.settings["mode"] = 2 if glide > 0 else int(legato)
        if not mono:
            self.notes.append("Polyphonic voice behavior omitted; HPDG808 renders a monophonic bass")
        if master <= 0:
            raise ValueError("master volume is zero")

    def pitch_route(self, label, source, dest, semitones, unsupported):
        if source not in ENV_SOURCES or dest is None or unsupported or self.routes >= 8:
            self.notes.append(f"{label}: modulation omitted")
            return
        self.routes += 1
        prefix = f"advMod{self.routes}"
        self.settings.update({prefix + "Src": ENV_SOURCES[source], prefix + "Dst": dest})
        self.put(prefix + "Amt", semitones / 24, -1, 1)

    def wave(self, table, frame, letter, default):
        stem = Path(str(table).replace("\\", "/")).stem.casefold() if table else ""
        if stem == "basic shapes":
            if 1 <= frame <= len(BASIC_SHAPES):
                if abs(round(frame) - frame) > 0.02 or frame > 4:
                    self.notes.append(f"Oscillator {letter}: Basic Shapes frame {frame:.2f} approximated")
                return BASIC_SHAPES[round(frame) - 1]
            self.notes.append(f"Oscillator {letter}: Basic Shapes frame {frame:.2f} is outside known range")
        elif stem in NAMED_WAVES:
            return NAMED_WAVES[stem]
        elif stem in ("", "default shapes"):
            if frame > 1.02:
                self.notes.append(f"Oscillator {letter}: non-default frame omitted")
            return default
        else:
            self.notes.append(f"Oscillator {letter}: wavetable {table!r} replaced with saw")
        return 2

    def xml_bytes(self):
        if not any(self.settings.get(key) for key in ("advOscAOn", "advOscBOn", "advOscCOn", "advSubOn")):
            raise ValueError("no enabled, audible oscillator could be converted")
        safe_name = "".join(c for c in self.name if c in "\t\n\r" or 0x20 <= ord(c) <= 0xD7FF
                            or 0xE000 <= ord(c) <= 0xFFFD or 0x10000 <= ord(c) <= 0x10FFFF)
        preset = ET.Element("HPDG808Preset", name=safe_name, version="1")
        ET.SubElement(preset, "BassSettings", {key: f"{value:.8g}" for key, value in self.settings.items()})
        return ET.tostring(preset, encoding="utf-8", xml_declaration=True)


def read_serum1(data, name):
    if len(data) < 60 or (data[:4], data[8:12], data[16:20]) != (b"CcnK", b"FPCh", b"XfsX"):
        raise ValueError("expected a Serum 1 FXP chunk")
    chunk_size = struct.unpack_from(">I", data, 56)[0]
    if chunk_size > len(data) - 60 or chunk_size == 0:
        raise ValueError("invalid FXP chunk size")
    z = zlib.decompressobj()
    raw = z.decompress(data[60:60 + chunk_size], MAX_BYTES + 1)
    if len(raw) > MAX_BYTES or not z.eof or len(raw) < 0x4008:
        raise ValueError("truncated or oversized Serum 1 state")
    v = struct.unpack_from("<228f", raw, 0x3460)
    if not all(map(math.isfinite, v)):
        raise ValueError("non-finite Serum 1 parameters")
    patch = Patch(name, 1)
    routed = []
    for i, osc in enumerate(("A", "B")):
        if v[212 + i] <= 0.5:
            continue
        p = v[1 + i * 13:14 + i * 13]
        offset = 0x3C08 + i * 512
        table = raw[offset:offset + 512].split(b"\0", 1)[0].decode("utf-8", "replace")
        wave = patch.wave(table, 1 + p[10] * 6, osc, 2)
        patch.oscillator(osc, wave, round(p[2] * 8 - 4), round(p[3] * 24 - 12) + (p[9] - 0.5) * 128,
                         p[4] * 200 - 100, p[0], p[1] * 2 - 1, 1 + round(p[5] * 15),
                         p[6] ** 2 if p[6] >= 0 else 0, p[12], p[11], v[172 + i])
        if p[0] > 0:
            routed.append(v[40 + i] > 0.5)
        if v[168 + i] > 0 or v[164 + i] < 0.5 or v[178 + i] > 0:
            patch.notes.append(f"Oscillator {osc}: warp, nonstandard tracking or unison stack omitted")

    if v[215] > 0.5:
        patch.sub({0: 0, 2: 1}.get(round(v[170] * 4), 2), round(v[171] * 8 - 4), v[33])
        if v[43] > 0.5 or abs(v[34] - 0.5) > 0.001:
            patch.notes.append("Sub oscillator filter routing or pan omitted")
    if v[214] > 0.5:
        patch.notes.append("Noise oscillator omitted")
    for i, start in enumerate((35, 51, 56)):
        a, h, d, s, r = v[start:start + 5]
        bends = any(abs(x - y) > 0.02 for x, y in zip(v[71 + i * 3:74 + i * 3], (0.5, 0.666, 0.666)))
        patch.envelope(i, 32000 * a ** 5, 4000 * h ** 4, 32000 * d ** 5,
                       s ** 2 if i == 0 else s, 32000 * r ** 5, bends)

    mono = legato = keytrack = False
    for offset in (0x4C48, 0x4C44, 0x4B9C):
        if len(raw) >= offset + 0x38:
            switches = struct.unpack_from("<14f", raw, offset)
            if switches[0] == switches[8] == 0.5 and switches[12] == 1.0:
                mono, legato, keytrack = (switches[i] > 0.5 for i in (4, 5, 13))
                if switches[6] or switches[7]:
                    patch.notes.append("Portamento always/scaled modes approximated")
                break
    if v[216] > 0.5 and any(routed):
        for divisor in (95, 89, 88):
            index = round(v[44] * divisor)
            if abs(v[44] * divisor - index) < 0.001:
                break
        mode = SERUM1_FILTERS.get(index)
        if mode is None:
            patch.notes.append(f"Filter model {index} omitted")
        else:
            patch.filter(mode, v[45], v[46], v[47] * 20, int(keytrack))
            if not all(routed) or v[49] < 0.999 or abs(v[50] - 0.5) > 0.001:
                patch.notes.append("Filter routing, wet/dry mix or stereo split approximated")
    patch.global_params(v[0], 8000 * v[65] ** 5, mono, legato)
    if v[65] > 0 and abs(v[66] - 0.5) > 0.01:
        patch.notes.append("Portamento curve approximated")
    for name, enabled in zip(("Distortion", "Flanger", "Phaser", "Chorus", "Delay", "Compressor",
                              "Reverb", "EQ", "FX Filter", "Hyper"), v[154:164]):
        if enabled > 0.5:
            patch.notes.append(f"{name} effect omitted")

    for slot in range(32):
        marker = bytes((0x80, slot, 0xFF))
        at = slot * 40 + 33 if slot < 16 else raw.find(marker, 0x3C08)
        if at < 0 or raw[at:at + 3] != marker or at + 3 > len(raw):
            continue
        offset = at - 33
        amount, scale = struct.unpack_from("<ff", raw, offset + 4)
        src, aux = struct.unpack_from("<HH", raw, offset + 20)
        dest = struct.unpack_from("<H", raw, offset + 26)[0]
        if src and math.isfinite(amount) and math.isfinite(scale) and abs(amount) > 1e-5:
            target, span = SERUM1_PITCH.get(dest, (None, 0))
            patch.pitch_route(f"Matrix {slot + 1}, destination {dest}", src, target,
                              amount * clamp(scale, 0, 1) * span, aux or raw[offset + 12])
    return patch


def read_serum2_container(data):
    if not data.startswith(b"XferJson\0") or len(data) < 25:
        raise ValueError("expected a Serum 2 XferJson container")
    boundary = 17 + struct.unpack_from("<Q", data, 9)[0]
    if boundary + 8 >= len(data) or boundary > 1024 * 1024:
        raise ValueError("invalid Serum 2 metadata size")
    meta = json.loads(data[17:boundary])
    if not isinstance(meta, dict) or meta.get("fileType") != "SerumPreset":
        raise ValueError("expected SerumPreset metadata")
    size, encoding = struct.unpack_from("<II", data, boundary)
    if encoding != 2 or not 0 < size <= MAX_BYTES:
        raise ValueError("unsupported payload encoding or size")
    try:
        import cbor2
        import zstandard
    except ImportError as exc:
        raise ValueError("Serum 2 requires cbor2 and zstandard (see tools/requirements-serum.txt)") from exc
    compressed = data[boundary + 8:]
    try:
        frame = zstandard.get_frame_parameters(compressed)
        if frame.content_size not in (zstandard.CONTENTSIZE_UNKNOWN, size) or frame.window_size > MAX_BYTES:
            raise ValueError("Serum 2 zstd frame disagrees with the container size")
        decoded = zstandard.ZstdDecompressor().decompress(compressed, max_output_size=size, allow_extra_data=False)
        if len(decoded) != size:
            raise ValueError("incorrect Serum 2 payload size")
        state = cbor2.loads(decoded, allow_duplicate_keys=False, max_depth=64)
    except (zstandard.ZstdError, cbor2.CBORDecodeError) as exc:
        raise ValueError(f"invalid Serum 2 payload: {exc}") from exc
    if not isinstance(state, dict) or "Oscillator0" not in state:
        raise ValueError("Serum 2 payload lacks oscillator state")
    return meta, state


def read_serum2(data, name):
    meta, state = read_serum2_container(data)
    name = meta.get("presetName") or name
    if not isinstance(name, str):
        raise ValueError("invalid Serum 2 preset name")
    patch = Patch(name, 2)
    routed = []
    for i, osc in enumerate(("A", "B", "C")):
        source = module(state, f"Oscillator{i}")
        p = plain(source)
        if number(p, "kParamEnable", int(i == 0)) <= 0.5:
            continue
        kind = p.get("kParamType", "kOsc_Wavetable")
        if kind != "kOsc_Wavetable":
            patch.notes.append(f"Oscillator {osc}: {kind} engine omitted")
            continue
        wt = module(source, f"WTOsc{i}")
        w = plain(wt)
        frame = number(w, "kParamTablePos", 1)
        if number(wt, "numFrames") == 14336 and frame > 7 and frame <= 256:
            frame = 1 + (frame - 1) * 6 / 255
            patch.notes.append(f"Oscillator {osc}: legacy table position rescaled")
        wave = patch.wave(wt.get("relativePathToWT"), frame, osc, 2)
        patch.oscillator(osc, wave, round(number(p, "kParamOctave")),
                         number(p, "kParamPitch") + number(p, "kParamCoarsePit"), number(p, "kParamFine"),
                         number(p, "kParamVolume", 0.75), number(p, "kParamPan") / 50,
                         round(number(p, "kParamUnison", 1)), math.sqrt(max(0, number(p, "kParamDetune", 0.2))),
                         number(w, "kParamInitialPhase", 180) / 360, number(w, "kParamRandomPhase", 100) / 100,
                         number(p, "kParamDetuneWid", 100) / 100)
        if w.get("kParamWarpMenu") not in (None, "kOff", "kNone") or number(w, "kParamWarp"):
            patch.notes.append(f"Oscillator {osc}: warp omitted")
        routing = plain(module(state, f"RoutingSlot{i}"))
        if number(p, "kParamVolume", 0.75) > 0:
            default_route = "kRoutingDestFilter" if i == 0 else "kRoutingDestDirect"
            routed.append(routing.get("kParamRoutingDest", default_route) == "kRoutingDestFilter")
        if number(routing, "kParamFXBus1Level") or number(routing, "kParamFXBus2Level"):
            patch.notes.append(f"Oscillator {osc}: FX bus sends omitted")

    sub = module(state, "Oscillator4")
    p = plain(sub)
    if number(p, "kParamEnable") > 0.5:
        s = plain(module(sub, "SubOsc4"))
        shape = {"kSine": 0, "kTriangle": 1}.get(s.get("kParamShape", "kSine"), 2)
        patch.sub(shape, round(number(p, "kParamOctave")), number(p, "kParamVolume", 0.75))
    if number(plain(module(state, "Oscillator3")), "kParamEnable") > 0.5:
        patch.notes.append("Noise oscillator omitted")
    for i in range(3):
        p = plain(module(state, f"Env{i}"))
        bends = any(abs(number(p, key, default) - default) > 1 for key, default in
                    (("kParamCurve1", 50), ("kParamCurve2", 66.6), ("kParamCurve3", 66.6)))
        sustain = number(p, "kParamSustain", 1)
        patch.envelope(i, 1000 * number(p, "kParamAttack", 0.005), 1000 * number(p, "kParamHold"),
                       1000 * number(p, "kParamDecay", 2), sustain ** 2 if i == 0 else sustain,
                       1000 * number(p, "kParamRelease", 0.075), bends)

    f = plain(module(state, "VoiceFilter0"))
    if number(f, "kParamEnable") > 0.5 and any(routed):
        name = f.get("kParamType", "MgL12")
        mode = SERUM2_FILTERS.get(name) if isinstance(name, str) else None
        if mode is None:
            patch.notes.append(f"Filter 1 model {name!r} omitted")
        else:
            patch.filter(mode, number(f, "kParamFreq", 1), number(f, "kParamReso", 10) / 100,
                         number(f, "kParamDrive") / 5, number(f, "kParamKeyTrack") / 100)
            if not all(routed) or number(f, "kParamWet", 100) < 99.9 or number(f, "kParamStereo", 50) != 50:
                patch.notes.append("Filter routing, wet/dry mix or stereo split approximated")
    if number(plain(module(state, "VoiceFilter1")), "kParamEnable") > 0.5:
        patch.notes.append("Serum 2 second filter/routing omitted")
    p = plain(module(state, "Global0"))
    patch.global_params(number(p, "kParamMasterVolume", 0.7), 1000 * number(p, "kParamPortamentoTime"),
                        number(p, "kParamMonoToggle") > 0.5, number(p, "kParamLegato") > 0.5)
    for i in range(3):
        for fx in module(state, f"FXRack{i}").get("FX", []):
            if isinstance(fx, dict):
                patch.notes.extend(f"{key} effect omitted" for key in fx if isinstance(key, str) and key.startswith("FX"))
    if plain(module(state, "Arp0")) or module(state, "ClipPlayer0").get("activeClip", -1) not in (-1, None):
        patch.notes.append("Arpeggiator or clips omitted")
    for i in range(64):
        slot = module(state, f"ModSlot{i}")
        p = plain(slot)
        amount = number(p, "kParamAmount")
        if abs(amount) < 1e-5:
            continue
        src, aux = slot.get("source", (0, 0))
        parameter = slot.get("destModuleParamName", "")
        osc = slot.get("destModuleID")
        dest = span = None
        if slot.get("destModuleTypeString") == "Oscillator" and type(osc) is int and 0 <= osc <= 2:
            span = SERUM2_PITCH.get(parameter)
            dest = osc + 2 if span else None
        patch.pitch_route(f"Matrix {i + 1}, {parameter}", src, dest,
                          amount * (span or 0) / 100, aux or number(p, "kParamBipolar"))
    return patch


def collect_sources(inputs):
    seen = set()
    for path in inputs:
        if path.is_dir():
            candidates = sorted(p for p in path.rglob("*") if p.is_file() and p.suffix.lower() in EXTENSIONS)
            base = path
        else:
            candidates = [path]
            base = path.parent
        for source in candidates:
            identity = source.resolve()
            if identity not in seen:
                seen.add(identity)
                yield source, source.relative_to(base)


def write_preset(target, content, overwrite):
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(prefix=".serum-", suffix=".tmp", dir=target.parent, delete=False) as handle:
        pending = Path(handle.name)
        try:
            handle.write(content)
            handle.close()
            if overwrite:
                pending.replace(target)
            elif os.name == "nt":
                # Windows rename fails when the destination exists.
                pending.rename(target)
            else:
                os.link(pending, target)
        finally:
            handle.close()
            pending.unlink(missing_ok=True)


def convert(inputs, output_dir, overwrite, flatten):
    report = []
    claimed = set()
    for source, relative in collect_sources(inputs):
        if flatten:
            relative = Path(relative.name)
        target = output_dir / relative.with_suffix(".hpbass")
        row = {"source": str(source), "target": str(target)}
        try:
            if source.suffix.lower() not in EXTENSIONS:
                raise ValueError("expected .fxp or .SerumPreset")
            is_serum1 = source.suffix.lower() == ".fxp"
            row["serum_version"] = 1 if is_serum1 else 2
            with source.open("rb") as stream:
                data = stream.read(MAX_BYTES + 1)
            if len(data) > MAX_BYTES:
                raise ValueError("preset exceeds the 64 MiB input limit")
            patch = (read_serum1 if is_serum1 else read_serum2)(data, source.stem)
            row.update(name=patch.name, notes=patch.notes, settings=patch.settings)
            content = patch.xml_bytes()
            if str(target).casefold() in claimed:
                target = target.with_name(f"{target.stem} (Serum {patch.version}){target.suffix}")
            if flatten and not overwrite:
                base = target
                number = 2
                while True:
                    try:
                        write_preset(target, content, False)
                        break
                    except FileExistsError:
                        target = base.with_name(f"{base.stem} ({number}){base.suffix}")
                        number += 1
            else:
                if str(target).casefold() in claimed:
                    raise FileExistsError(f"output already exists: {target}")
                write_preset(target, content, overwrite)
            row["target"] = str(target)
            claimed.add(str(target).casefold())
            row["status"] = "approximate" if patch.notes else "converted"
        except (OSError, ValueError, TypeError, IndexError, OverflowError, zlib.error, struct.error) as exc:
            row.update(status="error", error=str(exc))
        report.append(row)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sources = parser.add_mutually_exclusive_group(required=True)
    sources.add_argument("input", nargs="?", type=Path, help="Serum .fxp, .SerumPreset, or folder (recursive)")
    sources.add_argument("--input-list", type=Path, help="JSON file containing selected preset paths")
    parser.add_argument("--flatten", action="store_true", help="Write all presets directly into the output folder")
    parser.add_argument("--out", type=Path, required=True, help="Output folder for .hpbass files")
    parser.add_argument("--report", type=Path, help="JSON report path (default: output/serum-report.json)")
    parser.add_argument("--overwrite", action="store_true", help="Replace existing outputs and report")
    args = parser.parse_args()
    if args.input_list:
        try:
            paths = json.loads(args.input_list.read_text(encoding="utf-8-sig"))
            if not isinstance(paths, list) or not paths or any(not isinstance(p, str) or not p for p in paths):
                raise ValueError("expected a nonempty JSON array of paths")
            inputs = [Path(p) for p in paths]
        except (OSError, ValueError) as exc:
            parser.error(f"invalid input list: {exc}")
    else:
        if not args.input.exists():
            parser.error(f"input does not exist: {args.input}")
        inputs = [args.input]
    report_path = args.report or args.out / "serum-report.json"
    if report_path.suffix.lower() != ".json":
        parser.error("report must be a .json file")
    try:
        report_path.parent.mkdir(parents=True, exist_ok=True)
        with report_path.open("w" if args.overwrite else "x", encoding="utf-8") as file:
            rows = convert(inputs, args.out, args.overwrite, args.flatten)
            json.dump({"presets": rows, "headroom_db": HEADROOM_DB,
                       "fidelity": "Parameter approximations; source audio not matched"},
                      file, indent=2, ensure_ascii=True)
            file.write("\n")
    except OSError as exc:
        parser.exit(2, f"{exc}\n")
    errors = sum(row["status"] == "error" for row in rows)
    approximations = sum(row["status"] == "approximate" for row in rows)
    print(f"{len(rows) - errors} converted ({approximations} with notes), {errors} failed. Report: {report_path}")
    if not rows:
        print("No Serum presets found.", file=sys.stderr)
    return int(bool(errors or not rows))


if __name__ == "__main__":
    sys.exit(main())
