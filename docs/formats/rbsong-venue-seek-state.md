# RBSong venue seek-state reconstruction

Version 0.2680.0 adds an evidence-bounded, read-only reconstruction of venue state at a requested time:

```text
RB4PCBuilder.exe <input.rbsong> --reconstruct-rbsong-venue-state <input.mid> <seconds> <report.json>
```

The reconstruction walks the stable venue timeline through the requested time and retains only the latest literal key for each property classified as `persistent-step-state`. Simultaneous keys retain source order, so a later key for the same property replaces an earlier key at the same timestamp.

The report deliberately excludes and counts:

- `momentary-command` candidates such as `world_event` and `lightpreset_keyframe`;
- the `pattern_keys` authoring-marker candidate;
- unclassified properties, including the under-sampled `manual_cams` observation;
- any property absent from the supplied classification registry.

The output labels its semantics `candidate-not-renderer-contract`. It is suitable for deterministic seeking and further corpus study, but it does not claim that an original Harmonix renderer consumes every retained value as a persistent visual state. No native data is modified.