# RBSong writer readiness

Version 0.2640.0 makes the native-writer boundary machine-readable:

```text
RB4PCBuilder.exe <input.rbsong> --audit-rbsong-writer-readiness <report.json>
```

A strictly readable file is not automatically writable. Versions 0.4680.0–0.4800.0 preserve binary envelopes and the complete recursive raw type-descriptor tree. Version 0.4920.0 completes and independently validates the lossless rewriter. The report now returns `losslessModel: true`, `writerReady: true`, and zero blockers.

The report embeds the per-file structural census so every decision remains tied to a measured input shape.

## Consequence

RB4PC may losslessly rewrite observed native `rbsong` families and transport a user-owned original/template through native-song assembly. It must not semantically create or modify venue graphs until independently verified authoring rules exist.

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
## Complete-file writer and independent validation (v0.4920.0)

```text
RB4PCBuilder.exe <input.rbsong> --roundtrip-native-rbsong <new-output.rbsong>
```

The serializer emits the complete resource recursively from the retained model: raw packed object IDs, headers, layers, tombstones in source order, inline envelopes/resources, component/property definitions, recursive descriptors, and typed values. The CLI writes under `.rb4pc-part`, requires source/output size and SHA-256 equality, strictly reparses the staging file, and publishes by rename; failures remove staging and existing destinations are never overwritten.

Across the local corpus, 68/68 strict inputs produced 3,032,047 byte-identical output bytes with zero hash mismatches and zero staging residue; the same eight malformed inputs remained rejected. Independent `LibForge.RBSong.RBSongResource.Load(Stream)` accepted all 68 Builder outputs across resource versions 14/15/16/17 and entity versions 20/23/30. LibForge's own rewriter was not used as evidence because it raised a null-field exception after reading; independent read acceptance and Builder's exact hashes are the claimed evidence.

`writerReady` means lossless rewriting of the observed families. It does not prove semantic authoring of a new venue graph from MIDI or arbitrary metadata. Whole-song assembly must preserve a user-owned original/template `rbsong` until independently verified authoring rules exist.

## Transactional native-song integration (v0.4960.0)

`--assemble-native-song-with-rbsong` and `--assemble-native-song-with-rbsong-and-art` stage the complete resource, require its output SHA-256 to equal the source SHA-256, strictly reparse it, and publish only as part of the atomic song directory. Schema 7/8 manifests bind both hashes. The runtime independently serializes the parsed tree and compares every byte with the stored file; tampering is rejected, restoration is accepted, and a late artwork failure leaves neither staging nor destination residue.

A real ten-file transport transaction measured 14,922,797 bytes and retained SHA-256 `327ef39c607509ae64829be6752154175a884354b84b41aa7bc4776920e7d69a` across source, output, and manifest. This is transport evidence only: it does not establish that an arbitrary template has correct venue semantics for a different song. `nativeConversionComplete` therefore remains false.