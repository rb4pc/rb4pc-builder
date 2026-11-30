# RBSong writer readiness

Version 0.2640.0 makes the native-writer boundary machine-readable:

```text
RB4PCBuilder.exe <input.rbsong> --audit-rbsong-writer-readiness <report.json>
```

A strictly readable file is not automatically writable. Versions 0.4680.0–0.4800.0 preserve binary envelopes and the complete recursive raw type-descriptor tree. Version 0.4880.0 completes the recursive typed value model. The report now returns `losslessModel: true` while retaining `writerReady: false` with one blocker:

1. no independently validated native writer/consumer round-trip exists.

The report embeds the per-file structural census so every decision remains tied to a measured input shape.

## Consequence

RB4PC must not create or modify native `rbsong` files yet. Copying the original bytes would be lossless archival transport, not a writer. Reconstructing bytes from the current tree could erase unknown data or change version-specific envelopes.

## Path to a writer

Writer work requires preserving every raw field, replacing JSON-only values with a lossless typed value tree, byte-identical round-trips for all four valid version families, deliberate malformed-input rejection, and independent Forge/RBVR consumer validation. Until every condition is met, RBSong support remains read-only.

## Version-23+ layer-envelope evidence (v0.4680.0)

The layer model now retains the signed 32-bit envelope field whenever the layer version is 23 or newer, exposes it in tree JSON, and includes it in census shapes. A synthetic nonzero sentinel verifies exact retention. Reprocessing the local logical corpus kept 68 strict successes and the same eight deliberate malformed-input rejections; the 68 valid trees contain 132 such fields with five observed literal values: `3`, `5`, `19`, `24`, and `25`. No meaning is assigned to these values.
## Tombstone preservation evidence (v0.4720.0)

The lossless model now retains every consumed revision-3+ empty-object record in source order, including packed layer/index identity, revision, source ordinal, and its two or three signed 32-bit payload words. Logical `objects` remain separate, so read-only consumers retain their prior behavior. A synthetic revision-3 record verifies nonzero words and ordering. Across the local logical corpus, the strict boundary remains 68 accepted and eight malformed records rejected; 67 tombstones are retained, consisting of two two-word revision-3 payloads and 65 three-word revision-4+ payloads. All observed tombstones occur at source ordinal 1. These literal words are preserved without assigning semantics.
## Inline-envelope preservation evidence (v0.4760.0)

Each layer now retains its signed inline-resource marker literally and retains the four conditional signed words when the marker equals 1. Tree JSON and census output expose the envelope without changing the existing grouped resource view. A synthetic marker-1 record verifies four nonzero/zero words. Reprocessing the local corpus keeps 68 strict successes and eight malformed rejections across 136 layers. Observed markers are `1`, `14`, `15`, `16`, and `17`; all 18 marker-1 layers carry the exact conditional tuple `2,0,1,17`. The other marker values are preserved as observed and are not assigned semantics.
## Recursive type-descriptor evidence (v0.4800.0)

Every property now owns a public recursive descriptor retaining its signed raw code, canonical display name, optional signed 64-bit struct reference count, ordered member names, and ordered child descriptors. JSON exposes the same tree. The synthetic array-of-struct fixture verifies codes `256`/`15`, member ordering, and reference count `0`. Across the unchanged 68-valid/eight-malformed corpus boundary, the model retains 18,504 descriptor nodes, 16 raw codes (`0,3,5,7,8,9,10,11,12,13,15,16,261,266,267,271`), 2,030 struct descriptors with literal reference value `0`, and maximum recursive depth 3. No semantics are invented for raw codes.
## Exact encoded-value retention (v0.4840.0)

Every property now retains the exact byte interval consumed by its verified descriptor-driven decoder, alongside the decoded JSON view. Tree reports expose the retained bytes as lowercase hexadecimal. The synthetic fixture verifies nonempty capture without changing decoded venue behavior. Across the unchanged 68-valid/eight-malformed corpus boundary, all 12,036 property values retain nonempty intervals totaling 2,508,557 bytes. This is the byte-exact reconstruction oracle for the next typed-value implementation; it deliberately does not remove `general-property-values` until a recursive typed model reproduces every retained interval.
## Recursive typed values and exact reconstruction (v0.4880.0)

Every property owns a recursive typed value containing its raw type code, value class, signed and unsigned fields, exact float bit patterns, strings, and ordered children. Arrays and structs recurse through their verified descriptors; composite game-object IDs, resource paths, colors, and driven properties retain every constituent field. The internal encoder reconstructs every value and requires equality with the v0.4840.0 byte oracle during parsing. Across the unchanged 68-valid/eight-malformed boundary, 1,613,986 nodes in 11 classes (`array`, `boolean`, `color`, `driven_prop`, `float`, `game_object_id`, `resource_path`, `signed`, `string`, `struct`, `unsigned`) reproduce all 2,508,557 encoded bytes. Maximum value depth is 2. This establishes a lossless model, but a complete-file writer remains gated on independent consumer validation.
