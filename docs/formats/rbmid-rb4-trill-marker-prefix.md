# RB4 native TrillMarkers-prefix writer

Version 0.4120.0 extends deterministic native RB4 serialization through the complete `TrillMarkers` section, ending exactly at `drumMixesOffset`.

## Command

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-trill-marker-prefix <output.bin>
```

The result remains an explicitly partial, non-overwriting binary prefix rather than a complete `rbmid_pc`.

## Verified transformation

MIDI note 127 in `PART BASS` or `PART GUITAR` defines an expert trill region with identical start/end ticks. This is distinct from lane-marker behavior: note 127 is accepted as a lane marker only for drums.

The writer collects distinct expert gem lanes (notes 96–100) whose starts lie in the half-open interval `[start,end)`, converts them to zero-based fret indices, sorts them, and writes the two values. The available oracle proves only regions containing exactly two distinct frets, so any other cardinality is rejected instead of generalized speculatively.

Empty slots write `difficultyCount = 0`. Non-empty slots write four difficulties with three empty arrays and the markers in the expert array.

## Independent verification

The two observed markers are both in `pullmeunder`: one bass interval and one guitar interval. Both contain source lanes 3/4 and serialize literal fret pair `3/4`.

Across the ForgeTool 0.1.19 RB4 oracle:

- 68/68 prefixes are byte-identical through `drumMixesOffset`;
- 680,248/680,248 bytes match;
- both trill regions, their intervals, matrices, and fret pairs match.

An in-memory regression fixture covers both eligible tracks, empty slots, exact two-fret validation, canonical ordering, and separation from lane-marker note handling. The next writer slice begins with drum mixes; complete-file output remains disabled.