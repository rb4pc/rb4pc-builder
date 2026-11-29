# RB4 five-fret HOPO and no-tail rules

Version 0.4200.0 resolves the format-specific RB4 flag rules for every ForgeTool-generated `PART BASS` and `PART GUITAR` gem.

## HOPO

RB4 stores HOPO as false for every easy and medium gem. Hard and expert use the verified interval rule:

1. the current gem has exactly one lane;
2. its lane mask is disjoint from the preceding gem mask;
3. its start-to-start distance is strictly less than 170 ticks;
4. the difficulty-relative `base + 5` marker forces HOPO;
5. the `base + 6` marker forces strum and takes precedence.

Marker intervals are half-open. This format condition resolves all 181 differences produced by applying the RBVR rule to every difficulty.

## No-tail

The canonical RB4 cutoff is difficulty-specific:

- expert stores no-tail when the serialized RB4 duration is at most 120 ticks;
- easy, medium, and hard store no-tail when the duration is strictly less than the stored 170-tick threshold.

This resolves six expert events with lengths 125–135 in `freewill` and `trueconfessions`. It also distinguishes RB4 from the previously corpus-equivalent RBVR candidates.

The duration input is the already verified RB4 duration: highest-numbered component-lane duration, or zero when a same-tick lane is duplicated.

## Corpus proof

The format-aware correlator was rerun against all 68 ForgeTool 0.1.19 RB4 files and their source MIDI:

- 134/134 five-fret tracks have exact difficulty counts;
- 270,323/270,323 gems match tick, RB4 duration, and lane mask;
- 270,323/270,323 HOPO flags match;
- 270,323/270,323 no-tail flags match.

The regression fixture now exercises the canonical RB4 no-tail path. Drum gems remain a separate format-specific investigation before the complete `GemTracks` block can be written.