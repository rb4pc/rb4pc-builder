# Native RB4 markup-prefix writer

Version 0.4440.0 extends deterministic native RB4 serialization through all six markup arrays and ends exactly at `vrEventsOffset`, which is also `midiResourceOffset` for RB4 files.

## Canonical mapping

The `MARKUP` MIDI track supplies the arrays. Notes 0–11 become `soloNotes1`; notes 12–23 become `soloNotes3` with 12 subtracted; note 127 becomes `soloNotes2` and stores velocity as its offset. Notes 36–64 are grouped by start tick into chords, reduced modulo 12, deduplicated, and sorted. Each chord ends at the next chord start, while the last retains ForgeTool's `0x7fffffff` sentinel. Valid `[sololoop N]` commands use the corresponding measure boundary in both loop arrays. RB4 output writes no intervening RBVR-event block.

## Verification

Across 68 independently generated ForgeTool RB4 files:

- 68/68 prefixes are byte-identical through `vrEventsOffset`;
- all 9,288 markup records match;
- all 27,801 nested chord pitches match;
- 17,187,907 cumulative prefix bytes match exactly;
- repeated generation is deterministic and output remains non-overwriting.

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-markup-prefix <output.bin>
```

The output remains an explicitly partial prefix, not a complete `rbmid_pc`. The embedded MIDI resource, global MIDI timing tables, and final fields remain required.