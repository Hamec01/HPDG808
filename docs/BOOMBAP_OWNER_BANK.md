# Boom Bap owned bass bank — 2026-12-02

All 48 released Boom Bap program slots are replaced in place by complete HPDG808 patches. The bank uses all 25 owner recordings, `Pattern 1_51.wav` through `Pattern 1_75.wav`. No external sample folder is needed to play the factory sounds. Classic has 16 sounds, Dusty, Jazzy, Underground and Lofi Rap have 8 each. The former Gold slots now belong to Classic.

Each patch contains an evolving, band-limited drawn-wave resynthesis and an embedded sample layer from the same recording. This is HPDG808's native resynthesis, oscillator, sampler, envelopes, filters, drive and master processing. Python only prepares references, invokes native rendering, measures audio and adjusts saved gain.

The original files are untouched. Preparation uses the first 380 ms, before the recorded note changes (notably source 61 at approximately 460 ms). Native cycle extraction uses the measured C root. The sample retains the attack, blends smoothly from 120 to 200 ms into a period extracted from that recording, then loops at the declared root. Resynthesis retains evolving frames through the first frame at/after 230 ms, then holds the last frame for a held MIDI note. Recordings with more than 12 dB transient/body disparity use HPDG808's clean compressor before both layers are made. This controls the attack without forcing an inaudibly quiet sustain.

Most recordings have a C1 fundamental, 32.70319566 Hz; some have C2, 65.40639133 Hz. These actual frequencies, rather than FL Studio's octave labels, are stored in the preset, plugin state and HPDG project. MIDI note 36 produces C2, 65.40639133 Hz. Sample transpose is measured-root-to-played-note; no fixed octave correction is assumed.

Second-harmonic-heavy sources 54 and 64 exposed a period-lock error in automatic resynthesis. The optional known-root path now selects whole fundamental periods from the start. The existing automatic path retains its previous behavior. The final dry synth's dominant harmonic matches every source; the cosine similarity of the first 20 harmonic magnitudes in the 200–350 ms body is at least 0.9955. The existing oscillator Phase control is fitted to isolated native renders of its sample layer; dry body correlation exceeds 0.99997 for every patch. These are body measurements, not a claim of sample-identical transients or a substitute for DAW audition.

## Engine and compatibility

- `advDrawA` routes the shared drawn waveform into Advanced oscillator A. `advSampleOn` enables the pitch-following sample alongside the Advanced engine. Both are appended opt-in parameters, default false; default-false properties are omitted from old serialized settings.
- The sample and oscillator use the same Advanced amplitude envelope and velocity. Factory sounds start at their saved output gain, including the first transient. New layered sounds sustain beyond the old eight-second one-shot limit and stop on MIDI release.
- Factory content is decoded/cached before playback. HPDG shares cached settings and WAV bytes; sample decoding and reference analysis do not run in the audio callback.
- Factory sample ownership is stored separately from explicit user sample loading. Selecting a different genre clears a previous factory layer; explicitly loaded user samples retain the existing preservation policy.
- `.hpbass`, standalone state and HPDG state persist exact sample root metadata. Old states without it retain automatic detection. Existing standalone projects retain their saved settings; older Boom Bap states are labeled `Saved Boom Bap Sound` rather than being presented as a new factory patch.
- Program numbers 0–47 stay in place. Retired parameter rows remain only for recognizing saved factory copies, outside the sound browser. Non-Boom-Bap compatibility is checked against an immutable pre-change native renderer.

## Rebuild and verification

Canonical source identities, SHA256 hashes, C roots, slot mapping and style recipes are in `tools/boombap_owner_recipes.json`. Native preparation is in `Tests/Bass808OwnerLab.cpp`; the installed resources are `Source/Bass808/Factory/BoomBap/BB01.hpbass` through `BB48.hpbass`.

With Python, numpy, scipy and soundfile available, build `HPDG_Bass808Snapshot`, then run from the HPDG808 checkout:

```powershell
python tools/boombap_owner_bank.py prepare --source '<owned recordings folder>'
python tools/boombap_owner_bank.py make
python tools/boombap_owner_bank.py ab
python tools/boombap_owner_bank.py align
python tools/boombap_owner_bank.py render
python tools/boombap_owner_bank.py level
python tools/boombap_owner_bank.py final
python tools/boombap_owner_bank.py ab
python tools/check_boombap_owner.py fidelity
python tools/boombap_owner_bank.py install
```

Rebuild after installing resources. `prepare` verifies all source hashes and can be repeated after the old bank has been replaced. `--work` selects a different scratch folder; `--exe` selects a native lab executable. Do not run `make` over calibrated patches without repeating render/level/final.

`check_boombap_owner.py specs` writes a 730-render matrix: all 48 patches, MIDI 24/28/36/40/48, 44.1/48/96 kHz, plus five representative patches at 64/1024 samples alongside 256. Render it with `--adv-render <matrix_spec.txt> <matrix folder> 120`, then run `check_boombap_owner.py audio`. Checks cover measured pitch in two held-note windows, true peak, C2 level consistency, high-frequency energy, low-side energy, DC, waveform steps, MIDI release and buffer invariance.

Native CTest adds OwnerEngine and OwnerFactory checks for layer routing, rate/buffer/note combinations, gain linearity, harmonic-period identity, long held notes, preset slot identity, root persistence and sample ownership. The HPDG integration test covers every substyle, factory rotation, project round-trip, locks, user replacement samples and lane strip controls.

Final evidence and measured ranges are in `quality-lab/boombap-owner-2026-12-02/`; the HPDG integration report is `../HPDG/docs/audit/BOOMBAP_OWNER_BASS_2026-12-02.md`. Build HPDG and HPDG808 through HUB for the owner's DAW audition. No installation or release publication is performed by this work.
