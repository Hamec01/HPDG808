# Bass mix controls

Both editions use the same voice, master and preset finishing pass. HPDG also applies its lane controls, the kick sidechain, the optional [C] buses and mix protection. The additional gain table in BassPluginLevels.inc belongs only to the separate instrument.

## MIX

Punch adds up to 12 dB at note onset with a 32 ms time constant. Pitch Drop and Pitch Time on SYNTH are the original pitch envelope. Neither of those old automation IDs changed.

Drop sets the loss in dB over Drop Time. The second stage falls by 6 dB per Tail interval. Drop at zero bypasses both stages. This contour multiplies the existing envelope of each Classic or Advanced voice. It is latched at a new attack, so a glide keeps the tail and a choked voice finishes its own fade. Drive, the source wave, the original envelope and master processing all affect the final drop.

## MASTER

- Ratio at Auto keeps Auto Dyn. Negative values compress with automatic makeup and positive values expand. A ratio above unity selects manual compression up to 20 to 1 and ignores Auto Dyn. Threshold, Attack, Release, Makeup and Mix work in both modes. Mix is a linear dry/wet blend after makeup. Zero passes the dry signal.
- The 50 Hz, 220 Hz and 1 kHz bells each have 12 dB of cut or boost. The response plot includes them. They process the mono bass before dynamics.
- Clip In drives the stereo signal into a hard clip at 0.98 before the optional soft LIMIT. Zero bypasses clipping. Raise the input while listening to the harmonics and checking the output level.
- The new parameters are appended after the existing host controls. Old presets omit them and use neutral values. Existing project sound settings remain as saved.

## Checks

Run HPDG_Bass808Snapshot with --mix-check for the dynamics curve, attack, parallel mix, clip, EQ, contour, preset state and held G1 checks. The darkContours table is fitted on G1 and C2, using a first-second target of about -9.8 dBFS RMS and a 12 dB drop on G1 between 0–100 ms and 750–850 ms. The check uses full velocity. Recalculate the instrument gain table according to docs/UPSTREAM_SYNC.md after changing the shared bank.
