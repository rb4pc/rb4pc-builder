# Native `csv_pc` and `rbsong` research

## Verified ARK storage layer (v0.2280.0)

One RBVR PC ARK volume contains a protected logical stream. Its stored size is 60 bytes larger than the size declared by the HDR. A key-material block at the end of the volume derives an initial byte key; each stored byte is then decoded with a position-dependent rolling XOR key. RB4PC independently implements detection, bounded random-access decoding, and logical extraction without loading GameArchives or LibForge at runtime.

The result was checked against `GameArchives.Ark.ArkPackage.GetFile(...).GetStream()` for two records from a user-owned installation:

| Record | Logical bytes | SHA-256 | Result |
| --- | ---: | --- | --- |
| `gtrrhythm_mutes.csv_pc` | 121335 | `2fdafc45fd38e4889847c1a179b421cb37ffc21130b07fdfd039cea434b97ba9` | Byte-identical |
| `aintitfun.rbsong` | 32063 | `327ef39c607509ae64829be6752154175a884354b84b41aa7bc4776920e7d69a` | Byte-identical |

Normal unprotected ARK volumes still use direct bounded copying. Protected-volume detection validates the descriptor, key-material bounds, and logical range before reading.

## Logical `csv_pc`

The verified logical layout is:

1. little-endian `u32` format version `1`;
2. little-endian `u32` encoding value `2`;
3. one-byte separator `,`;
4. little-endian `u32` string-table size;
5. one NUL-terminated shared UTF-8 string table;
6. header count followed by `u32` offsets into that table;
7. row count, then a cell count and table offsets for each row.

The strict reader rejects unsupported header values, out-of-range offsets, missing NUL terminators, impossible counts, truncated data, and trailing bytes. All 65 corpus records parse successfully. The corpus contains 12 measured table shapes: six 54-header song-table row-count variants and six localization shapes with 5–7 headers. The protected validation sample produces 54 headers and 377 rows, matching LibForge. Inspect a logical file with:

```text
RB4PCBuilder.exe <input.csv_pc> --inspect-native-csv <report.json>
```

Version 0.5000.0 retains the exact string table plus every header and cell offset alongside the decoded text model. The serializer reconstructs the complete file from those structural fields. The transactional command stages, hashes, strictly rereads, and publishes only by rename:

```text
RB4PCBuilder.exe <input.csv_pc> --roundtrip-native-csv <new-output.csv_pc>
```

All 65 corpus records and 8,450,789 bytes round-trip byte for byte with zero mismatches. The outputs cover all 12 measured shapes, and independent `LibForge.CSV.CsvData.LoadFile(Stream)` accepts 65/65 with identical header/row dimensions. The corpus contains 59 song CSV files in 58 song directories: 58 `gtrrhythm.csv_pc` files and one additional `gtrrhythm_mutes.csv_pc`; six other tables are UI localization resources. Since the RBSong corpus spans 76 song directories, a song CSV is not universally present. This proves lossless rewriting and transport, not semantic creation of guitar-rhythm rows from MIDI.

## Logical `rbsong`

The structural reader currently accepts observed entity-resource versions 12–17. It reads the version, inline-layer names, version-gated prefix fields, entity payload offset, and entity version. Verified samples are:

- protected installed record: resource version 17, entity offset 20, entity version 30;
- loose ForgeTool-generated record: resource version 14, entity offset 12, entity version 20.

The loose version-14 sample also round-trips byte for byte through LibForge: 9491 bytes, SHA-256 `8477196eced23483a91c29f16000d14ce80716fa25a5cdc68e87d453842b97f`.

```text
RB4PCBuilder.exe <input.rbsong> --inspect-native-rbsong <report.json>
```

Version 0.2320.0 added the independent structural tree reader. Version 0.2360.0 now preserves values as typed JSON and recursively reads inline entity resources. Supported observed value encodings include floats, signed and unsigned integers, booleans, symbols, resource paths, colors, game-object identifiers, `DrivenProp`, structs, and arrays. Values are reported exactly as stored; their names are not treated as proof of gameplay semantics.

The installed version-17 validation record contains one inline `PropAnimResource` at `venue_authoring_data`, with entity/layer version 30 and 24 objects. The loose version-14 record contains the equivalent version-14/entity-20 resource with 23 objects. Both resources finish at the exact end of their input, contain no nested inline resources, and match the object/component/property shapes independently recovered through LibForge.

Strict end-to-end parsing succeeds for 68 of 76 installed records across seven measured outer/inline shapes. Six tutorial records remain rejected at the same invalid component counts where LibForge raises arithmetic overflow. `panama.rbsong` and `tutorial_maps2.rbsong` are also rejected because they declare strings larger than the remaining file; LibForge tolerates these truncated reads, but RB4PC keeps the strict bounds check and classifies them as malformed outliers.

Version 0.2400.0 additionally classifies the decoded `PropKeysSymCom` venue tracks. Across the 68 strict records, it finds 1,349 tracks targeting 25 `RBVenueAuthoring` properties; every stored key sequence is non-decreasing. See [RBSong venue tracks](rbsong-venue-tracks.md) for the measured distribution and the explicit interpretation boundary.

No `rbsong` writer or gameplay interpretation of the reported values is claimed.

## Next evidence steps

1. Classify stateful, momentary, and interpolated venue properties before connecting scheduled events to rendering.
2. Measure version-gated and unknown fields across every strict structural shape.
3. Add runtime venue semantics only after independent cross-sample validation.
4. Add writers only after byte-level and consumer-level validation of every supported structure.
