# Native RB4 overdrive/solo-prefix writer

Version 0.4280.0 extends deterministic native RB4 serialization through the complete `OverdriveSoloSections` block and ends exactly at `vocalTracksOffset`.

## Canonical structure

Every supported playable or vocal-family track stores four difficulty slots. Each slot stores six section-type arrays. ForgeTool reuses the same track-level section collections in all four slots:

- type 0: overdrive, sourced from MIDI note 116;
- type 1: solo, sourced from MIDI note 103 for drums, guitar, and bass;
- types 2–5: empty in canonical RB4 output;
- vocal-family tracks accept note 116 overdrive regions and keep the other five types empty.

Each record is two little-endian 32-bit integers: start tick and length in ticks. Records are ordered by start tick and stable MIDI source order. Track order follows the canonical playable order used by every preceding prefix section.

## Independent evidence

The type meanings and collection reuse were recovered from the locally installed ForgeTool 0.1.19 `LibForge.dll`. The implementation was then checked against 68 independently generated ForgeTool RB4 files:

- 68/68 prefixes are byte-identical through `vocalTracksOffset`;
- 12,596 serialized type-0 records and 256 serialized type-1 records match;
- all type-2 through type-5 arrays are empty;
- 13,116,406 cumulative prefix bytes match exactly;
- repeated generation is deterministic and output remains non-overwriting.

The counts above include the format-mandated four-difficulty repetition. They correspond to 3,149 distinct authored overdrive regions and 64 distinct authored solo regions before repetition.

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-section-prefix <output.bin>
```

The output is still an explicitly partial prefix, not a complete `rbmid_pc`. Vocal tracks and all later structures must be serialized and independently validated before complete-file or ForgeTool-readability claims are made.