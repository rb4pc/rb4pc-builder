# Native RB4 global-fields-prefix writer

Version 0.4360.0 extends deterministic native RB4 serialization through the complete global/timing field block and ends exactly at `mapsOffset`.

## Canonical fields

The writer emits ForgeTool 0.1.19's fixed `1`, `-1`, `100.0`, empty auxiliary tick/float array, one vocal-range record, HOPO threshold 170, playable-track count, final `EVENTS` tick, zero byte, and preview interval. Vocal ranges are calculated across MIDI pitches 36–84; files without vocal notes retain the canonical `(0 ms, tick 0, low 100, high 0)` RB4 sentinel. `[preview_start]`/`[preview_end]` set explicit endpoints, while `[preview]` sets a 30-second interval with ForgeTool's exact double-to-float timing order.

## Verification

Across 68 independently generated ForgeTool RB4 files:

- 68/68 prefixes are byte-identical through `mapsOffset`;
- all 68 vocal-range records match, including nine no-vocal sentinels;
- all auxiliary tick/float arrays are canonically empty;
- every playable-track count, preview endpoint, and final `EVENTS` tick matches;
- final ticks span 54,780 through 702,721 in the corpus;
- 16,671,344 cumulative prefix bytes match exactly;
- repeated generation is deterministic and output remains non-overwriting.

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-global-prefix <output.bin>
```

The output remains an explicitly partial prefix, not a complete `rbmid_pc`. Per-track map arrays and all subsequent structures remain required.