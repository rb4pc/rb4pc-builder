# RB4 native ProMarkers-prefix writer

Version 0.4040.0 extends deterministic native RB4 serialization through the complete `ProMarkers` section, ending exactly at `laneMarkersOffset`.

## Command

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-pro-marker-prefix <output.bin>
```

The output remains a partial, non-overwriting binary prefix rather than a complete `rbmid_pc`.

## Verified transformation

Every canonical playable-track slot begins with sentinel record `(tick 0, flags 0)` and ends with two zero 32-bit fields. Only `PART DRUMS` has additional records in the observed RB4 oracle.

Drum notes define half-open active intervals and literal bits:

- MIDI note 110 contributes bit `4`;
- MIDI note 111 contributes bit `8`;
- MIDI note 112 contributes bit `16`.

At every distinct start or end tick, the writer applies all simultaneous interval deltas and emits the resulting active-bit mask. It preserves boundary records even when the mask does not change. This is required by contiguous note-110 intervals in `maninthebox`, where ForgeTool writes two adjacent records with flag `4` at ticks 171840 and 171960.

## Independent verification

Against the ForgeTool 0.1.19 RB4 oracle:

- 68/68 prefixes are byte-identical through `laneMarkersOffset`;
- 675,908/675,908 bytes match;
- all 2,707 pro-marker records match;
- all eight observed values (`0`, `4`, `8`, `12`, `16`, `20`, `24`, `28`) are reproduced;
- every trailing field remains the verified canonical `0/0` pair.

An in-memory regression fixture covers the sentinel, simultaneous bits, half-open ends, the unchanged-mask contiguous boundary, empty non-drum slots, and the trailing constants. The next writer slice begins with lane markers; complete-file output remains disabled.