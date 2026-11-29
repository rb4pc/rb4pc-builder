# RB4 native LaneMarkers-prefix writer

Version 0.4080.0 extends deterministic native RB4 serialization through the complete `LaneMarkers` section, ending exactly at `trillMarkersOffset`.

## Command

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-lane-marker-prefix <output.bin>
```

The result remains an explicitly partial, non-overwriting binary prefix rather than a complete `rbmid_pc`.

## Verified transformation

A source marker becomes one expert-difficulty region with identical start/end ticks:

- `PART DRUMS` accepts MIDI marker notes 126 and 127;
- `PART BASS` and `PART GUITAR` accept note 126 only; observed note 127 in both five-fret tracks of `pullmeunder` is intentionally absent from ForgeTool RB4 output;
- vocal and harmony slots have no observed lane-marker authoring.

The stored lane mask is the union of expert gems (MIDI notes 96–100) whose start tick lies in the half-open marker range `[start,end)`. Bit `1 << (note - 96)` is used. For drums only, the note-96 kick bit is excluded; this produces the verified zero-mask drum regions in the `maps2` family.

A slot with no accepted markers writes only `difficultyCount = 0`. A non-empty slot writes four difficulties, with three zero-length arrays followed by the expert records. Regions are ordered by start tick and MIDI source order.

## Independent verification

Against the ForgeTool 0.1.19 RB4 oracle:

- 68/68 prefixes are byte-identical through `trillMarkersOffset`;
- 678,344/678,344 bytes match;
- all 31 regions in 14 non-empty slots across 13 songs match;
- all seven observed masks (`0`, `2`, `4`, `8`, `16`, `20`, and combined `24`) are reproduced from source gems.

An in-memory regression fixture covers drum kick exclusion, multi-lane union, empty-slot encoding, accepted note 126, drum note 127, and ignored five-fret note 127. The next writer slice begins with trill markers; complete-file output remains disabled.