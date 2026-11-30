# Native RB4 embedded-MIDI-prefix writer

Version 0.4480.0 extends deterministic native RB4 serialization through the complete embedded MIDI track resource and ends exactly at `midiTimingOffset`.

## Canonical mapping

The standard-MIDI parser retains every supported channel, tempo, time-signature, and text event in source order. The writer emits the canonical magic 2, last-track final tick, per-track header byte 1, `-1` for the first and `EVENTS` tracks, fixed-width absolute-tick events, and one string-pool entry per text event. Note-on events with velocity zero are normalized to note-off, matching ForgeTool. Text indices are bounded to 16 bits and all ticks and counts are checked before writing.

## Verification

Across 68 independently generated ForgeTool RB4 files:

- 68/68 prefixes are byte-identical through `midiTimingOffset`;
- all 777 embedded tracks match;
- all 2,103,299 fixed-width events match;
- all 81,512 string-pool entries match;
- 34,853,760 cumulative prefix bytes match exactly;
- repeated generation is deterministic and output remains non-overwriting.

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-embedded-midi-prefix <output.bin>
```

The output remains an explicitly partial prefix, not a complete `rbmid_pc`. Global MIDI timing tables, checked track names, and final exact-EOF closure remain required.