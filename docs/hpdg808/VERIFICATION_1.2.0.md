# HPDG 808 1.2.0 - verification (2026-12-02)

Checked:
- Release build of the VST3 and Standalone; installer compiled by Installer/Build-HPDG808.ps1.
- HPDG808 tests: 10 of 11 pass (PresetBrowser, DrawWave, SynthTimeline, AutoGrid, OscB, Memphis, Trio, Wavetable,
  OwnerEngine, OwnerFactory). HPDG808_ClassicGolden: 39 of 1281 renders differ in hash only (RMS and peak equal to
  0.000 dB); this drift existed before 1.2.0 and is inaudible. It is being investigated.
- The same engine in HPDG: HPDG_Bass808Lab and HPDG_Sub808EngineCheck pass (every factory preset peaks below
  0 dBFS at C1 / F1 / C2 and C3; exported one-shots end at silence).
- Installer SHA-256 and size in release.json match the file.

Not checked yet:
- A real install on a clean machine; the Standalone and the VST3 in a DAW.
