# RBSong venue property classification

Version 0.2520.0 adds evidence-labelled behavior candidates for the 25 observed `RBVenueAuthoring` symbol properties.

```text
RB4PCBuilder.exe <input.rbsong> --classify-rbsong-venue <report.json>
```

Every report declares `candidate-not-renderer-contract`. These labels guide further investigation; they are not permission to apply effects.

## Corpus result

Across 68 strict records and 51,291 keys:

| Candidate behavior | Properties | Meaning |
| --- | ---: | --- |
| `persistent-step-state` | 21 | A symbol selects a discrete value until a later key replaces it |
| `momentary-command` | 2 | Repeated symbols and vocabulary indicate commands rather than stored state |
| `authoring-marker` | 1 | Named start/end pattern markers describe authoring structure |
| `unclassified` | 1 | Current corpus is insufficient |

`lightpreset_keyframe` is a high-confidence command candidate: its vocabulary is `first`/`next`/`prev`, and 13,486 of 13,604 keys repeat the immediately preceding symbol. `world_event` is a moderate command candidate because its event vocabulary strongly aligns with MIDI text-event positions. `pattern_keys` is a moderate authoring-marker candidate. `manual_cams` remains unclassified because it appears in only one strict record.

The remaining 21 properties are structural candidates for persistent step state. This includes intensity, spotlight, singalong, fog, crowd, post-processing, light preset, and camera-shot selectors. Symbol keys cannot encode numeric interpolation themselves; a selected asset may still perform internal transitions, so the classification does not claim visual interpolation semantics.

## Measured evidence

Reports include track/key counts, distinct-value counts, adjacent identical symbols, and tracks beginning at or before musical position zero. Literal symbols are never trimmed or normalized.

## Boundary

No renderer behavior, seek-state reconstruction, interpolation rule, or writer is enabled by this classification. Investigation must continue with outlier records, under-sampled properties, unknown native fields, and consumer behavior.