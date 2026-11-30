# RBSong writer readiness

Version 0.2640.0 makes the native-writer boundary machine-readable:

```text
RB4PCBuilder.exe <input.rbsong> --audit-rbsong-writer-readiness <report.json>
```

A strictly readable file is not automatically writable. The current report intentionally returns `losslessModel: false` and `writerReady: false` with six blockers:

1. the version-23+ entity-layer field is consumed but not preserved;
2. revision-3+ empty-object/tombstone payload fields are consumed but not preserved;
3. inline-resource marker/envelope fields are consumed but not preserved;
4. recursive type descriptors are rendered canonically but raw writable codes are not retained;
5. most property values are stored as typed JSON text rather than a mutable lossless value model;
6. no independently validated native writer/consumer round-trip exists.

The report embeds the per-file structural census so every decision remains tied to a measured input shape.

## Consequence

RB4PC must not create or modify native `rbsong` files yet. Copying the original bytes would be lossless archival transport, not a writer. Reconstructing bytes from the current tree could erase unknown data or change version-specific envelopes.

## Path to a writer

Writer work requires preserving every raw field, replacing JSON-only values with a lossless typed value tree, byte-identical round-trips for all four valid version families, deliberate malformed-input rejection, and independent Forge/RBVR consumer validation. Until every condition is met, RBSong support remains read-only.