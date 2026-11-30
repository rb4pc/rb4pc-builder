# RBSong writer readiness

Version 0.2640.0 makes the native-writer boundary machine-readable:

```text
RB4PCBuilder.exe <input.rbsong> --audit-rbsong-writer-readiness <report.json>
```

A strictly readable file is not automatically writable. Version 0.4680.0 preserves the formerly discarded version-23+ entity-layer envelope field. The current report still returns `losslessModel: false` and `writerReady: false` with five blockers:

1. revision-3+ empty-object/tombstone payload fields are consumed but not preserved;
2. inline-resource marker/envelope fields are consumed but not preserved;
3. recursive type descriptors are rendered canonically but raw writable codes are not retained;
4. most property values are stored as typed JSON text rather than a mutable lossless value model;
5. no independently validated native writer/consumer round-trip exists.

The report embeds the per-file structural census so every decision remains tied to a measured input shape.

## Consequence

RB4PC must not create or modify native `rbsong` files yet. Copying the original bytes would be lossless archival transport, not a writer. Reconstructing bytes from the current tree could erase unknown data or change version-specific envelopes.

## Path to a writer

Writer work requires preserving every raw field, replacing JSON-only values with a lossless typed value tree, byte-identical round-trips for all four valid version families, deliberate malformed-input rejection, and independent Forge/RBVR consumer validation. Until every condition is met, RBSong support remains read-only.

## Version-23+ layer-envelope evidence (v0.4680.0)

The layer model now retains the signed 32-bit envelope field whenever the layer version is 23 or newer, exposes it in tree JSON, and includes it in census shapes. A synthetic nonzero sentinel verifies exact retention. Reprocessing the local logical corpus kept 68 strict successes and the same eight deliberate malformed-input rejections; the 68 valid trees contain 132 such fields with five observed literal values: `3`, `5`, `19`, `24`, and `25`. No meaning is assigned to these values.
