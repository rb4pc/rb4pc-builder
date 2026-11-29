# Native RB4 GemTracks-prefix writer

Version 0.4240.0 extends deterministic native RB4 serialization through the complete `GemTracks` block and ends exactly at `overdriveSoloOffset`.

## Forge timing compatibility

The two millisecond fields are reproduced from the actual ForgeTool/MidiCS arithmetic rather than from a rounded tick-duration approximation:

- `StartMillis` is `(float)StartTime * 1000.0f`;
- `LengthMillis` is `(uint16)((EndTime - StartTime) * 1000.0)`;
- `StartTime` and `EndTime` use MidiCS's combined tempo/time-signature anchors, event-wise accumulated anchor times, and its format-specific 480-tick interpolation.

This distinction resolves 66,911 start-time bit differences and 4,291 one-millisecond duration differences from simpler mathematically equivalent formulas. The strict reader now retains `LengthMillis` instead of discarding it.

## Drum gems

Each playable drum note is one record; simultaneous notes are not combined. Canonical ordering is start tick, then end tick, then MIDI source order. HOPO is false and no-tail is true. The final word is `1` only for yellow, blue, or green cymbals and `0` for kicks, red pads, and toms. Tom notes 110/111/112 use half-open intervals, with the ForgeTool three-tick marker anticipation on hard and expert.

## Five-fret gems

Guitar and bass notes are grouped into lane masks. The RB4 duration comes from the highest-numbered component lane, while duplicate same-tick/same-lane notes produce zero duration. Easy and medium disable HOPO; hard and expert use automatic HOPO plus force-HOPO/force-strum markers. The no-tail and final-word rules reproduce the ForgeTool implementation, including the final word being set only when neither of the first two lane bits is present. Vocal-family slots retain the canonical four empty difficulty arrays.

## Verification

The writer was compared with 68 independently generated ForgeTool 0.1.19 RB4 files:

- 68/68 prefixes are byte-identical through `overdriveSoloOffset`;
- 557,110/557,110 serialized gems match;
- 12,967,846 cumulative output bytes match;
- all start-time floats and 16-bit millisecond durations match exactly;
- repeated generation is deterministic and output remains non-overwriting.

The command is deliberately named as a prefix operation:

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-gem-track-prefix <output.bin>
```

The output is not a complete `rbmid_pc`. Overdrive/solo matrices and all subsequent sections remain required before complete-file publication or ForgeTool consumer validation.