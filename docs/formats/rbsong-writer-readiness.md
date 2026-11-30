# RBSong writer readiness

Version 0.2640.0 makes the native-writer boundary machine-readable:

```text
RB4PCBuilder.exe <input.rbsong> --audit-rbsong-writer-readiness <report.json>
```

A strictly readable file is not automatically writable. Versions 0.4680.0 and 0.4720.0 preserve the formerly discarded version-23+ layer envelope and revision-3+ tombstone records. The current report still returns `losslessModel: false` and `writerReady: false` with four blockers:

1. inline-resource marker/envelope fields are consumed but not preserved;
2. recursive type descriptors are rendered canonically but raw writable codes are not retained;
3. most property values are stored as typed JSON text rather than a mutable lossless value model;
4. no independently validated native writer/consumer round-trip exists.

The report embeds the per-file structural census so every decision remains tied to a measured input shape.

## Consequence

RB4PC must not create or modify native `rbsong` files yet. Copying the original bytes would be lossless archival transport, not a writer. Reconstructing bytes from the current tree could erase unknown data or change version-specific envelopes.

## Path to a writer

Writer work requires preserving every raw field, replacing JSON-only values with a lossless typed value tree, byte-identical round-trips for all four valid version families, deliberate malformed-input rejection, and independent Forge/RBVR consumer validation. Until every condition is met, RBSong support remains read-only.

## Version-23+ layer-envelope evidence (v0.4680.0)

The layer model now retains the signed 32-bit envelope field whenever the layer version is 23 or newer, exposes it in tree JSON, and includes it in census shapes. A synthetic nonzero sentinel verifies exact retention. Reprocessing the local logical corpus kept 68 strict successes and the same eight deliberate malformed-input rejections; the 68 valid trees contain 132 such fields with five observed literal values: `3`, `5`, `19`, `24`, and `25`. No meaning is assigned to these values.
## Tombstone preservation evidence (v0.4720.0)

The lossless model now retains every consumed revision-3+ empty-object record in source order, including packed layer/index identity, revision, source ordinal, and its two or three signed 32-bit payload words. Logical `objects` remain separate, so read-only consumers retain their prior behavior. A synthetic revision-3 record verifies nonzero words and ordering. Across the local logical corpus, the strict boundary remains 68 accepted and eight malformed records rejected; 67 tombstones are retained, consisting of two two-word revision-3 payloads and 65 three-word revision-4+ payloads. All observed tombstones occur at source ordinal 1. These literal words are preserved without assigning semantics.
