<p align="center">
  <img src="assets/branding/logo4.png" alt="RB4PC Builder" width="760">
</p>

# RB4PC Builder

RB4PC Builder is an experimental clean-room project for developing independent
PC tools and runtime components compatible with assets supplied by users from
their own legally obtained copy of Rock Band 4.

The project does **not** include or distribute game executables, songs, console
libraries, original HDR/ARK archives, encryption keys, or other proprietary
game content. RB4PC Builder is not yet a complete Rock Band 4 PC port.

<p align="center">
  <strong><a href="https://github.com/rb4pc/rb4pc-builder/wiki">Open the RB4PC Builder Wiki</a></strong>
</p>

## Port Progress

**Estimated progress toward a complete PC port: ~35%.** This is a milestone
estimate. Physical Stratocaster and reconnection validation are outside its scope.

| Component | Status | Current coverage |
| --- | --- | --- |
| Builder GUI and PC archive inspection | Working | Opens supported PC files and HDR/ARK sets. The File Viewer supports browsing, preview, and extraction. |
| Song conversion | Verified on samples | Writes supported PC song assets, including native chart and metadata files. Validation covers selected songs. |
| Gameplay runtime | Verified on samples | Supports full songs, difficulty selection, results, practice, and calibration. Gameplay tests use keyboard and simulated GIP input. |
| Texture and interface conversion | In progress | Converts verified PS4 texture families and reads selected converted UI assets. Broader format and screen coverage is pending. |
| Stage conversion | In progress | Industrial and Basement run in the PC runtime. Spotlight playback and materials have been tested locally, including a visual comparison of Industrial with the PS4 version. |
| Full PS4-to-PC game build | In progress | Builds PC HDR/ARK archives for selected assets. Full archive conversion and the boot-to-gameplay flow for the original game are pending. |

See the [project wiki](https://github.com/rb4pc/rb4pc-builder/wiki) for milestone
history and technical details.

## Using the Builder GUI

### 1. Open the Builder

Run `RB4PCBuilderGUI.exe`. The main window provides buttons for opening PC
files and folders and a **Tools** menu containing the available catalogs and
audits.

The Windows release package contains only `RB4PCBuilderGUI.exe` and the iconless CLI `RB4PCBuilder.exe`; the other executables produced by development builds are optional diagnostic tools and are excluded from the package.

Current GUI inspection workflows accept PC-named ForgeTool output, validated
`*_pc.hdr` files, and folders containing PC HDR/ARK sets. Inputs named `_ps4`
are intentionally rejected because general direct PS4 conversion is not yet
supported.

### 2. Open a PC file

Select **Open File** and choose a supported PC file. When an HDR is selected,
the Builder verifies its PC filename, version-10 structure, path-hash index,
declared ARK volumes, and record table. The original file is not modified.

### 3. Open a PC folder

Select **Open Folder** and choose a directory containing PC-format files or
HDR/ARK sets. Catalog tools can scan the selected directory recursively.

Keyboard access is available for the current GUI workflows: `Ctrl+O` opens a PC
HDR, `Ctrl+L` clears the selected source, and the File Viewer supports `Ctrl+F`,
`Enter`, `Ctrl+E`, and `Ctrl+C` for search, preview, extraction, and copying the
selected internal path. See the Wiki for the complete guide.

Keep original game data in a separate, backed-up folder. Save reports and other
output to a different location whenever possible.

### 4. Convert a supported PS4 texture

Choose **Tools > Convert Supported PS4 Texture…**. The current write path accepts
only the verified linear magic-6/version-12 family with a 256×256 base image,
seven square mipmaps, flag 1, and consistent 4bpp or 8bpp storage. It writes a
new PC container plus a JSON manifest, preserves the source, and parses and
hash-verifies the output before reporting success. Other texture families are
rejected without creating an output.

### 5. Compare a PS4/PC texture pair

Generate a reproducible JSON comparison without modifying either input:

```text
RB4PCBuilder.exe <source-texture> --compare-texture-pair <reference-texture> <new-report.json>
```

The report records container versions, mipmap counts, payload hashes, and the
exact compatibility result.

Compare complete extracted source/reference trees with `RB4PCBuilder.exe <source-root>
--compare-texture-directories <reference-root> <new-report.json>`. Matching,
incompatible, and unmatched files are recorded separately.

### 6. Analyze a texture folder

Choose **Tools > Analyze Texture Conversion Folder…** to create a read-only JSON
plan. It scans `.png_ps4` and `.texture` candidates recursively and classifies
each as `convertible`, `readOnly`, or `invalid`, including its measured binary
family and a reason. No asset is modified. The same operation is available as:

```text
RB4PCBuilder.exe <texture-directory> --plan-texture-conversion <new-plan.json>
```

After reviewing the plan, the CLI can transactionally convert only supported
entries into a new output directory:

```text
RB4PCBuilder.exe <texture-directory> --convert-texture-batch <new-output-directory>
```

The output is first built under a temporary sibling directory. Any failure
removes that temporary tree; success publishes it atomically with per-texture
manifests and `batch-summary.json`. Verify a published batch independently with:

```text
RB4PCBuilder.exe <texture-directory> --verify-texture-batch <batch-directory> <new-report.json>
```

Verification reopens source and destination containers, recomputes hashes,
compares every mipmap payload, requires each manifest, and reports missing,
invalid, or unexpected files.

The same operations are available from **Tools > Convert Supported Texture Batch…**
and **Tools > Verify Converted Texture Batch…**. The GUI shows the plan counts and
final destination before conversion begins.
### 7. Build the verified asset pipeline

Choose **Tools > Build Verified Asset Pipeline…** or run:

```text
RB4PCBuilder.exe <asset-root> --convert-asset-pipeline <new-output-directory>
```

The transactional output contains `textures/`, `audio/`, individual manifests,
batch summaries, and `asset-pipeline-summary.json`. Only verified families are
written; all other assets remain untouched and are counted as skipped.

### 8. Generate an asset catalog

Open **Tools > PC Asset Catalog**, then choose one `*_pc.hdr` file or a folder
and select a destination for the JSON report.

The report summarizes archives, namespaces, extensions, asset categories, and
known native, intermediate, or unknown path families without extracting assets.

### 9. Plan extracted audio conversion

Choose **Tools > Analyze Audio Conversion Folder…** or run
`RB4PCBuilder.exe <audio-root> --plan-audio-conversion <new-report.json>`. The
read-only report separates runtime-ready Ogg/WAVE, extraction-ready embedded-Ogg
MOGG, research-only signatures, and invalid files. It performs no conversion.

Extract one verified embedded stream with `RB4PCBuilder.exe <source.mogg>
--extract-mogg-ogg <new-output.ogg>. The source remains unchanged and a SHA-256
manifest accompanies the new Ogg file.

Audit a complete native-audio candidate with `RB4PCBuilder.exe <source.mogg> --audit-native-audio <source.mogg.dta> <report.json>`. Version 0.5080.0 verifies complete decode, finite PCM and stereo mix, exact frame accounting, transport completion, and seek without rewriting the audio. Two distinct v10/embedded-Ogg production samples pass (15,296,738 frames total); NVorbis 0.10.5 independently decodes both, while exposing a documented 104-frame terminal difference on one sample. Protected/opaque MOGGs remain rejected. See [native audio compatibility](docs/formats/native-audio-compatibility.md).

### 10. Generate an audio catalog

Open **Tools > PC Audio Catalog**, select a PC HDR or folder, and choose a JSON
destination.

The report identifies supported MOGG/Ogg, RIFF/WAVE, RIFF/FEV, opaque,
unreadable, and unsupported or potentially protected audio records. Recognition
does not mean that every audio variant can already be played or converted.

### 11. Generate a character and animation catalog

Open **Tools > Character/Animation Inventory**, select a PC HDR or folder, and
choose a JSON destination.

The catalog reports aggregate structural measurements for character definitions,
animations, clips, skeletons, bone masks, and stances. Candidate fields are
measurements, not confirmed semantic definitions.

### 11a. Convert and verify `song.ini` metadata

Choose **Tools > Convert song.ini Metadata…** or run:

```text
RB4PCBuilder.exe <song.ini> --convert-song-metadata <new-metadata.json>
```

RB4PC writes canonical JSON to a temporary file, rereads and compares every supported field, hashes both files, and publishes a conversion manifest. Existing destinations are never overwritten. A transactional batch is also available:

```text
RB4PCBuilder.exe <song-root> --convert-song-metadata-batch <new-output-directory>
```

The first limited native writer encodes the independently reproduced `mogg_path`/`midi_path` structure:

```text
RB4PCBuilder.exe <file.mogg> --write-native-moggsong <file.rbmid> <new-output.moggsong_dta_pc>
```

The installed RBVR fixture, ForgeTool output, and RB4PC output were byte-identical. The observed fixed-size `songdta_pc` layout can also be inspected and reproduced byte for byte:

```text
RB4PCBuilder.exe <input.songdta_pc> --inspect-native-songdata <report.json>
RB4PCBuilder.exe <input.songdta_pc> --roundtrip-native-songdata <new-output.songdta_pc>
```

New native records can be created from `song.ini` with explicit `song_id` and `song_length` using `--convert-native-songdata`; optional defaults are deterministic and listed in the manifest. Versions 0.2280.0–0.2320.0 decode the verified protected PC ARK storage layer during extraction, read logical `csv_pc` tables, and inspect the verified single-layer entity tree of entity-resource `rbsong` versions 12–17:

```text
RB4PCBuilder.exe <input.csv_pc> --inspect-native-csv <report.json>
RB4PCBuilder.exe <input.csv_pc> --roundtrip-native-csv <new-output.csv_pc>
RB4PCBuilder.exe <input.rbsong> --inspect-native-rbsong <report.json>
RB4PCBuilder.exe <input.rbsong> --diagnose-native-rbsong <report.json>
RB4PCBuilder.exe <input.rbsong> --census-native-rbsong <report.json>
RB4PCBuilder.exe <input.rbsong> --audit-rbsong-writer-readiness <report.json>
RB4PCBuilder.exe <input.rbsong> --audit-rbsong-investigation <report.json>
RB4PCBuilder.exe <input.rbsong> --inspect-rbsong-venue <report.json>
RB4PCBuilder.exe <input.rbsong> --classify-rbsong-venue <report.json>
RB4PCBuilder.exe <input.rbsong> --correlate-rbsong-midi <input.mid> <report.json>
RB4PCBuilder.exe <input.rbsong> --build-rbsong-venue-timeline <input.mid> <report.json>
RB4PCBuilder.exe <input.rbsong> --reconstruct-rbsong-venue-state <input.mid> <seconds> <report.json>
```

Version 0.5000.0 completes lossless `csv_pc` rewriting: all 65 corpus files and 8,450,789 bytes round-trip exactly across 12 shapes, and LibForge independently accepts every output with matching dimensions. The exact string table and all offsets are preserved. The 59 song tables occur in only 58 of 76 observed song directories, so they are optional rhythm resources rather than a universal song requirement. Version 0.4920.0 likewise completes lossless `rbsong` rewriting for 68 strict files and 3,032,047 bytes. These writers prove preservation, not semantic creation of rhythm rows or venue graphs. The general `rbsong` report includes layers, objects, components, recursively typed property values, and inline `EntityResource` trees. Venue tools preserve every stored symbol, map verified quarter-note positions through the MIDI tempo map, schedule literal events, and label property behavior only as evidence-backed candidates. RB4PC does not yet provide semantic venue/rhythm authoring or rendering semantics. See [`csv_pc`/`rbsong` evidence](docs/formats/csv-rbsong-research.md), [venue-track evidence](docs/formats/rbsong-venue-tracks.md), [venue timing evidence](docs/formats/rbsong-venue-timing.md), the [read-only venue scheduler](docs/formats/rbsong-venue-scheduler.md), [venue property classification](docs/formats/rbsong-venue-property-classification.md), [malformed-outlier evidence](docs/formats/rbsong-outliers.md), the [structural census](docs/formats/rbsong-structural-census.md), the [writer-readiness audit](docs/formats/rbsong-writer-readiness.md), [venue seek-state reconstruction](docs/formats/rbsong-venue-seek-state.md), and the [investigation closure audit](docs/formats/rbsong-investigation-closure.md).
### 12. Inspect the native RBMID structure

The read-only RBMID probe recognizes raw RB4/RBVR containers and now validates
the complete observed binary structure, including embedded MIDI tracks, global
timing tables, checked track names, and exact end-of-file closure:

```text
rb4pc-rbmid-probe <input.rbmid_pc>
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-semantics <report.json>
rb4pc-rbmid-probe <input.rbmid_pc> --correlate-midi <notes.mid> <report.json>
rb4pc-rbmid-probe <input.mid> --write-rb4-lyric-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-drum-fill-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-animation-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-pro-marker-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-lane-marker-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-trill-marker-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-drum-mix-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-gem-track-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-section-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-vocal-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-global-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-map-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-markup-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-embedded-midi-prefix <output.bin>
rb4pc-rbmid-probe <input.mid> --write-rb4-native <new-output.rbmid_pc>
```

The expanded complete installed corpus contains 98 distinct readable RBVR payloads, all of which pass the complete structural reader and reach exact EOF without trailing bytes. The semantic-baseline audit also verifies corpus-wide derived relationships for track identity, playable/gem-track counts, timing coverage, preview order, and vocal range order. Paired MIDI correlation confirms all four five-fret difficulty counts, exact tick/shortest-lane-duration/lane geometry, and the complete HOPO rule across 134 guitar/bass tracks and 270,323 events. Drum correlation now reproduces all 286,787 individual gems, including canonical simultaneous-note order, exact millisecond fields, tom/cymbal boundaries, and final words. An independent ForgeTool oracle adds 68 deterministic RB4 files that all reach exact EOF, establishes RB4-specific vocal defaults and the no-vocal range sentinel, and verifies the format-specific highest-lane/duplicate-lane duration rule across all 270,323 paired guitar/bass events. The format-aware correlator also reproduces every five-fret RB4 HOPO and no-tail flag: easy/medium HOPO is disabled, hard/expert use the verified marker/interval rule, and expert no-tail uses the 120-tick boundary.
Version 0.5120.0 adds verified-audio schema-17/18 song assembly. `--assemble-verified-native-song-with-resources` and its artwork variant fully decode and mix the staged v10/Ogg audio, require exact frame accounting and seek, bind the audit report and source hashes, then publish atomically with RBSong and optional rhythm CSVs. The separate whole-song verifier completed 1,905 audio blocks and 657/657 autoplay hits on the real result; report-byte and frame-claim tampering were rejected. This preserves a user-owned resource set and does not semantically author rhythm rows or a venue graph. See [transactional native song assembly](docs/native-song-assembly.md). The manifest deliberately reports `nativeConversionComplete: false` while semantic authoring, remaining assets, final installation, and broader independent game-consumer proof remain unresolved.
Broader semantic interpretation and unobserved RB4/RBVR/Fuser variants remain under investigation; the tool does not modify existing native RBMID files. The prefix commands remain explicitly partial, while v0.4520.0 adds `--write-rb4-native` for a complete, deterministic RB4 `rbmid_pc`. Across the 68-song ForgeTool oracle, all 35,217,006 output bytes match through exact EOF, all files pass the strict reader, and ForgeTool 0.1.19 independently accepts generated output through both `rbmid2mid` and `reprocess`. See [RBMID structural-prefix evidence](docs/formats/rbmid-structural-prefix.md) and [drum-fill evidence](docs/formats/rbmid-drum-fills.md), and [animation evidence](docs/formats/rbmid-animations.md), and [pro-marker evidence](docs/formats/rbmid-pro-markers.md), and [lane-marker evidence](docs/formats/rbmid-lane-markers.md), and [trill-marker evidence](docs/formats/rbmid-trill-markers.md), and [drum-mix evidence](docs/formats/rbmid-drum-mixes.md), and [gem-track evidence](docs/formats/rbmid-gem-tracks.md), [overdrive/solo evidence](docs/formats/rbmid-overdrive-solo.md), [vocal-track evidence](docs/formats/rbmid-vocals.md), [global/timing-field evidence](docs/formats/rbmid-global-timing.md), [map-array evidence](docs/formats/rbmid-map-arrays.md), [markup-array evidence](docs/formats/rbmid-markup-arrays.md), [RBVR-event evidence](docs/formats/rbmid-rbvr-events.md), [embedded-MIDI-track evidence](docs/formats/rbmid-embedded-midi-tracks.md), the [structural closure audit](docs/formats/rbmid-structural-closure.md), the [semantic baseline](docs/formats/rbmid-semantic-baseline.md), the [five-fret MIDI correlation](docs/formats/rbmid-midi-five-fret-correlation.md), the [five-fret duration rule](docs/formats/rbmid-five-fret-duration.md), the [five-fret flag evidence](docs/formats/rbmid-five-fret-flags.md), the [drum correlation](docs/formats/rbmid-drums.md), [vocal field retention](docs/formats/rbmid-vocal-retention.md), the [vocal MIDI correlation](docs/formats/rbmid-vocal-correlation.md), the [vocal percussion correlation](docs/formats/rbmid-vocal-percussion.md), the [vocal-note flag correlation](docs/formats/rbmid-vocal-flags.md), the [vocal last-note rule](docs/formats/rbmid-vocal-last-note.md), the [vocal hidden-lyric rule](docs/formats/rbmid-vocal-hidden-lyrics.md), the [ForgeTool RB4 writer oracle](docs/formats/rbmid-forgetool-rb4-oracle.md), the [RB4 five-fret duration rule](docs/formats/rbmid-rb4-duration.md), the [RB4 five-fret flag rules](docs/formats/rbmid-rb4-five-fret-flags.md), the [native RB4 lyric-prefix writer](docs/formats/rbmid-rb4-lyric-prefix.md), the [native RB4 DrumFills-prefix writer](docs/formats/rbmid-rb4-drum-fill-prefix.md), the [native RB4 animation-prefix writer](docs/formats/rbmid-rb4-animation-prefix.md), the [native RB4 ProMarkers-prefix writer](docs/formats/rbmid-rb4-pro-marker-prefix.md), the [native RB4 LaneMarkers-prefix writer](docs/formats/rbmid-rb4-lane-marker-prefix.md), the [native RB4 TrillMarkers-prefix writer](docs/formats/rbmid-rb4-trill-marker-prefix.md), the [native RB4 DrumMixes-prefix writer](docs/formats/rbmid-rb4-drum-mix-prefix.md), the [native RB4 GemTracks-prefix writer](docs/formats/rbmid-rb4-gem-track-prefix.md), the [native RB4 overdrive/solo-prefix writer](docs/formats/rbmid-rb4-section-prefix.md), the [native RB4 VocalTracks-prefix writer](docs/formats/rbmid-rb4-vocal-prefix.md), the [native RB4 global-fields-prefix writer](docs/formats/rbmid-rb4-global-prefix.md), the [native RB4 map-array-prefix writer](docs/formats/rbmid-rb4-map-prefix.md), the [native RB4 markup-prefix writer](docs/formats/rbmid-rb4-markup-prefix.md), the [native RB4 embedded-MIDI-prefix writer](docs/formats/rbmid-rb4-embedded-midi-prefix.md), and the [complete native RB4 writer](docs/formats/rbmid-rb4-native-writer.md).

Version 0.5160.0 adds a per-song asset-completeness audit to `--scan-custom-songs`. Across 22 ready Rock Band VR custom packages, it measures 5,200 records in 16 extension families, publishes exact per-song counts and aggregate prevalence, and distinguishes `universal-observed` from `variable-observed` without claiming native requirements. CSV appears in 11/22 packages, lipsync in 8/22, and WAVE in 1/22; therefore none can be required unconditionally. See [per-song asset completeness evidence](docs/formats/song-asset-completeness.md).

Version 0.5200.0 remounts every generated PC HDR/ARK set and compares each ARK record SHA-256, size, and internal path with the source tree. A changed ARK byte is rejected. The real schema-17 transaction verified 13/13 records and 15,166,255 payload bytes, while the v0.5160.0 coverage baseline exposed eight still-absent universal-observed families. This proves exact transport, not game completeness. See [PC HDR/ARK content verification](docs/formats/pc-archive-content-verification.md).

Version 0.5240.0 separates that official/DLC prevalence baseline from the pinned ForgeTool `con2rbvr` custom-package contract. ForgeTool's source emits six families unconditionally and artwork conditionally; the real RB4PC schema-17 archive already contains five of the six. Its only Forge custom required-source gap is `.mogg.dta_dta_pc`. See [ForgeTool RBVR custom-package contract](docs/formats/forge-custom-package-contract.md).

Version 0.5280.0 adds `--convert-native-dta` for the missing compiled MOGG DTA family. A two-channel 205-byte fixture and a ten-channel 543-byte real mix match ForgeTool 0.1.19 byte for byte; independent DtxCS reads and rewrites both outputs exactly. Publication is transactional with semantic and byte round-trips, hashes, malformed-input rejection, and cleanup. See [native MOGG DTA PC writer](docs/formats/native-mogg-dta-pc.md).

Version 0.5320.0 integrates that writer into every new native-song transaction and runtime resolution. New schemas 19–26 and audio-audited schemas 33–34 bind the compiled mix and its conversion manifest, require semantic equality with the plaintext mix, canonical byte reserialization, hashes, tamper rejection, and rollback. The real `abcdefu` schema-33 directory contains 15 records; its generated HDR/ARK passes exact source-to-archive verification and the pinned Forge custom contract now reports 6/6 required families. `rb4pc-song-verify` still completes 1,905 blocks and 657/657 autoplay hits. `nativeConversionComplete` remains false pending final installation and independent target-consumer proof.

Version 0.5360.0 adds transactional package installation with `RB4PCBuilder.exe <source-dir> --install-song-packages <target-dir>`. Only ready packages satisfying all six pinned Forge custom core families are eligible. The installer refuses collisions, copies HDR/ARK into isolated staging, verifies sizes and SHA-256, publishes without overwriting, remounts every installed record with bounded locations, and rolls back files on failure. The real 15-record package installed as 15,168,620 bytes with unchanged HDR/ARK hashes; a second install was rejected without changing either file. See [verified song-package installation](docs/verified-song-installation.md).

Version 0.5400.0 adds `tools/verify-libforge-song-package.ps1`, a reproducible independent-reader gate using user-supplied ForgeTool/LibForge assemblies. ForgeTool 0.1.19 opened the installed HDR and emitted all 15 arkorder records; its own RBMID test returned `1 OK, 0 WARN, 0 ERROR`, and `csv2txt` recovered 54 columns and 377 rows. The library readers accepted both DTBs, songdata, RBMID, RBSong, both CSVs, and every bounded ARK record, reaching 6/6 required families. A one-byte DTB mutation was rejected. This is independent tool acceptance, not original-game acceptance, so `nativeConversionComplete` remains false. See [independent LibForge validation](docs/independent-libforge-validation.md).

Version 0.5440.0 adds `--build-pc-production-archive`. Unlike the 15-record development archive, the production profile includes only the six required native families, optional artwork, and the two recognized rhythm CSVs; source MIDI, plaintext mix, session data, audit reports, and conversion manifests remain outside the ARK. The real package is 8 records/15,104,113 payload bytes, verifies source-to-ARK hashes, installs as core-complete, and passes the independent LibForge gate at 6/6; ForgeTool emits exactly the same eight arkorder entries. Missing required assets abort with no HDR/ARK residue. See [production PC package profile](docs/production-song-package.md).

Version 0.5480.0 aligns the production HDR index and record layout with a real ForgeTool 0.1.19 custom package. RB4PC now implements ForgeTool's MurmurHash3 x86-32 flat bucket table, sentinel `-1` record flags, and native-family order; production GUIDs are deterministic but unique per short name. The decoder distinguishes `forge-flat-x86-32`, official `chained-x64-128`, and chained x86 layouts, so both the seven-record Forge reference and 237-record official package validate. The rebuilt eight-record package is deterministic, independently accepted, and uses the same core ordering/flags as ForgeTool. See [Forge package layout compatibility](docs/forge-package-layout-compatibility.md).

Version 0.5520.0 makes full extraction of generated Forge-style packages byte-verifiable and prevents ordinary payload bytes from falsely triggering protected-ARK decoding. A real Forge custom package and the RB4PC package were extracted record by record. The comparison exposes the next format gap: ForgeTool emits RBVR RBMID `0x2f`, while RB4PC currently emits structurally complete RB4 `0x10`; LibForge accepts both, but that does not prove target-game equivalence. RBSong is still a preserved template, not song-specific authoring. See [Forge payload semantic comparison](docs/forge-payload-semantic-comparison.md). `nativeConversionComplete` remains false.

Version 0.5560.0 adds deterministic native RBVR RBMID `0x2f` writing with the exact empty-VR-events transformation used by pinned ForgeTool `con2rbvr`. The real 312,505-byte output is byte-identical to an independent LibForge 0.1.19 reader/writer oracle, strictly parses to EOF, and ForgeTool recovers the original MIDI hash exactly. This standalone writer is not yet selected by assembly, and it does not invent non-empty VR events. See [native RBVR RBMID writer](docs/formats/rbmid-rbvr-native-writer.md).
Version 0.5600.0 selects that verified RBVR writer for every new native-song transaction. New schemas 35–42 and verified-audio schemas 49–50 bind `rbmidFormat: 47`; runtime resolution requires the schema, claim, parsed format, exact file boundary, and hash to agree, while older RB4 schemas remain supported. The real schema-49 assembly kept the byte-identical 312,505-byte RBMID, passed whole-song verification, produced an eight-record/15,104,153-byte production archive, re-extracted with 8/8 source hashes, and passed the independent LibForge gate at 6/6 required families. A changed format claim is rejected. RBSong is still preserved rather than song-specifically authored, so `nativeConversionComplete` remains false. See [integrated RBVR song assembly](docs/integrated-rbvr-song-assembly.md).
Version 0.5640.0 adds `--write-forge-rbsong`, a native deterministic version-14/entity-20 RBSong author for the pinned ForgeTool custom-song contract. On a real Forge package, RB4PC, ForgeTool's own converter, and the packaged RBSong are byte-identical at 9,491 bytes/SHA-256 `8477196eced23483a91c29f16000d14ce80716fa25a5cddc68e87d453842b97f`; ForgeTool independently reports `1 OK, 0 WARN, 0 ERROR`. The local `abcdefu` MIDI now yields its own 9,517-byte song-specific resource with 40/40 keys on MIDI text-event ticks and no keys outside the timeline. This writer was standalone at v0.5640.0 and does not claim general official-song venue semantics; v0.5680.0 integrates its bounded custom-song family into assembly. See [native Forge-compatible RBSong writer](docs/formats/native-forge-rbsong-writer.md).

Version 0.5680.0 integrates the Forge-compatible RBSong writer into native-song transactions. Schemas 51–54 and verified-audio schemas 59–62 bind the generated v14/20 resource to the assembled MIDI hash and require strict structural and byte-round-trip validation. Real `abcdefu` schema 61 produced the same ForgeTool-accepted 9,517-byte RBSong, passed 657/657 whole-song autoplay hits, built an eight-record/15,081,607-byte production archive, and passed the independent LibForge gate at 6/6 required families. CSV resources are still preserved rather than authored, and original-game acceptance remains unproved, so `nativeConversionComplete` stays false. See [integrated generated RBSong assembly](docs/integrated-generated-rbsong-assembly.md).
Version 0.5720.0 adds verified template-free assembly through `--assemble-verified-native-song-with-generated-rbsong-no-csv`. Corpus evidence shows song CSVs in only 58/76 directories and 45 distinct hashes among 58 guitar-rhythm tables; the pinned Forge custom core does not require them. Real `abcdefu` schema 59 passed 657/657 autoplay hits and produced exactly six records/14,839,674 payload bytes. ForgeTool enumerated all six, every source hash remounted, and LibForge accepted all 6/6 required families with no CSV. Matching user-owned CSVs can still be preserved, but RB4PC no longer needs an unrelated template. See [optional CSV and template-free package](docs/optional-csv-song-package.md).
Version 0.5760.0 extends transactional installation to that six-family package. Automated coverage requires six records, 6/6 core families, no CSV, hash-identical installed HDR/ARK files, a ready/core-complete post-install catalog, and collision-safe refusal of a repeat install. Real `abcdefu` installed two files/14,840,160 bytes; ForgeTool enumerated all six installed paths and LibForge again accepted every required family from the installed copies. See [template-free song installation](docs/template-free-song-installation.md).
Version 0.5800.0 adds `tools/target-consumer-validation.ps1` for the remaining original-game boundary. It prepares a collision-free verified installation, records a minimal hash receipt, collects only a short user-supplied pass/fail observation after manual testing, and moves the exact hash-verified files to a recoverable rollback directory. The protocol passed an isolated Prepare → Collect → Rollback fixture. A later local Rock Band VR attempt retained both installed package hashes but was blocked before a catalog verdict because Meta Horizon Link required compatible physical headset configuration; no original executable acceptance is claimed. See [original-game validation protocol](docs/original-game-validation-protocol.md).

Version 0.5840.0 separates package evidence from original-game evidence in that protocol. Receipts now publish `packageValidated: true`, while collection records `gameValidationStatus` as `accepted`, `rejected`, or `blocked`; a blocked hardware/runtime attempt can never set `gameValidated` or `provesOriginalGameAcceptance`. Automated coverage verifies the blocked state and rejects a changed installed payload before evidence collection. The local six-family package remains independently readable and hash-verified, but headset availability still prevents an original-game verdict, so `nativeConversionComplete` remains `false`.

Version 0.5880.0 adds `tools/compose-conversion-evidence.ps1`, which transactionally cross-checks the installed catalog, the independent LibForge report, the target receipt, and the target-consumer result. It pins the six required families, record counts, bounded reader acceptance, and identical installed file hashes. The real one-song/six-record report validates the package, independent reader, and installation while retaining `gameValidationStatus: blocked` and `nativeConversionComplete: false`. A changed ARK hash is rejected without report residue. See [composed conversion evidence](docs/composed-conversion-evidence.md).

Version 0.5920.0 extends that composition with live physical-file verification. Every receipt filename is confined to its source-package and game directories; current sizes and SHA-256 values are reread from both copies before publication. The real HDR/ARK pairs remain byte-identical, while an automated post-receipt ARK mutation is rejected without temporary or final residue. The report now distinguishes `sourcePackageFilesValidated` and `installedFilesValidatedLive`; the game result remains blocked and `nativeConversionComplete` remains `false`.

Version 0.5960.0 additionally requires a package rebuilt by the current Builder. A clean reconstruction from the retained transactional `abcdefu` directory reproduced the 486-byte HDR and 14,839,674-byte ARK byte for byte; the composed report now sets `deterministicRebuildValidated: true` only when source, installed, and rebuilt copies agree. A mutated rebuilt HDR is rejected without residue. Original-game validation remains blocked, so `nativeConversionComplete` stays `false`.

Version 0.6000.0 runs the pinned LibForge assemblies directly against that rebuilt package and requires a second report with matching reader-assembly hashes, HDR hash, record count, bounded entries, and accepted 6/6 families. The real rebuilt package passes and sets `rebuiltIndependentReaderValidated: true`; an incomplete rebuilt-reader report is rejected transactionally. This remains independent tool acceptance rather than original-game acceptance, so `nativeConversionComplete` stays `false`.

### 13. Generate a metadata catalog

Open **Tools > PC Metadata Catalog**, select a PC HDR or folder, and choose a
JSON destination.

The catalog covers `.rbsong`, `.songdta_pc`, `.moggsong_dta_pc`, `.csv_pc`, and
`.dta` records. It reports privacy-preserving HDR cohort coverage, aligned 32-bit
profiles, evidence classes, and bounded-offset candidates without recording
proprietary strings or internal paths.

A successful result shows that every profiled field received exactly one
structural evidence class.

### 14. Run the complete PC corpus audit

Open **Tools > Complete PC Corpus Audit**.

1. Choose **Yes** to select one `*_pc.hdr`, or **No** to select a folder.
2. Select an existing parent folder for the output.
3. The Builder creates a new `rb4pc-pc-audit` directory.

The destination must not already exist. The audit publishes five reports:

- `summary.json`
- `assets.json`
- `audio.json`
- `characters.json`
- `metadata.json`

The audit reports completion only when all catalog passes agree on their HDR
counts, no required record is unreadable, and metadata evidence classification
is complete. Publication is transactional and does not overwrite an existing
audit.

### 15. Read warnings correctly

A warning or an `unknown` classification does not automatically mean a file is
damaged. It means the current implementation cannot safely confirm that
structure. Preserve the JSON report when opening an issue, but never attach
copyrighted game files or extracted proprietary payloads.

## Documentation

For installation, formats, version history, project status, legal policy, and
the roadmap, visit the **[RB4PC Builder Wiki](https://github.com/rb4pc/rb4pc-builder/wiki)**.

RB4PC is an independent community project and is not affiliated with or endorsed
by Harmonix, Epic Games, Electronic Arts, Sony, or Microsoft. Rock Band and all
related trademarks belong to their respective owners.
