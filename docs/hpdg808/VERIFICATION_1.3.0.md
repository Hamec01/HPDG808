# HPDG 808 1.3.0 - verification (2026-12-21)

INTERNAL: do not publish.

Checked:
- Release build of the VST3 and Standalone, version 1.3.0 (also in the Windows file properties: the version resource
  was regenerated; the 1.2.0 binaries still said 1.1.0 there). Installer compiled by Installer/Build-HPDG808.ps1.
- All 15 HPDG808 tests pass (PresetBrowser, DrawWave, SynthTimeline, AutoGrid, OscB, Memphis, Trio, MixControls,
  PluginLevels, Wavetable, Warp, AdvancedSwitch, OwnerEngine, OwnerFactory, ClassicGolden).
- Isolated install and uninstall from a test build of the same installer: VST3, Standalone and documents installed,
  both binaries 1.3.0, nothing left after uninstall.
- Installer SHA-256 and size in release.json match the file.

Not checked yet:
- A real install on a clean machine; the Standalone and the VST3 in a DAW; listening to the new presets in this build.
