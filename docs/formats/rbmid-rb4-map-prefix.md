# Native RB4 map-array-prefix writer

Version 0.4400.0 extends deterministic native RB4 serialization through all three per-track map arrays and ends exactly at `markupOffset`.

## Canonical mapping

Every playable lyric track receives one slot in canonical drum, guitar, bass, vocal, and harmony order. Only `PART GUITAR` and `PART BASS` populate these arrays. MIDI notes 40–59 become left-hand positions 0–19 with start and duration stored as seconds and the trailing byte fixed to zero. Recognized text commands map to the ForgeTool enums: `HandMap_Default` through `HandMap_Solo` use codes 0–9, while `StrumMap_Default`, `StrumMap_Pick`, and `StrumMap_SlapBass` use codes 0–2. Other tracks and unrecognized commands produce no records.

## Verification

Across 68 independently generated ForgeTool RB4 files:

- 68/68 prefixes are byte-identical through `markupOffset`;
- all 688 hand-map records match;
- all 21,603 left-hand-position records match;
- all 51 strum-map records match;
- 16,963,615 cumulative prefix bytes match exactly;
- repeated generation is deterministic and output remains non-overwriting.

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-map-prefix <output.bin>
```

The output remains an explicitly partial prefix, not a complete `rbmid_pc`. Markup arrays and all subsequent structures remain required.