# Transactional native song assembly

Version 0.5040.0 integrates optional verified lossless song CSV resources into the RBSong-enabled native-song transaction. It accepts a user-owned original/template resource set and preserves every file byte for byte; it does not claim semantic authoring of new venue graphs or rhythm rows.

```text
RB4PCBuilder.exe <song.ini> --assemble-native-song <notes.mid> <song.mogg> <song.mogg.dta> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-art <notes.mid> <song.mogg> <song.mogg.dta> <art.png_ps4> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-rbsong <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-rbsong-and-art <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <art.png_ps4> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-resources <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <csv-directory> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-resources-and-art <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <csv-directory> <art.png_ps4> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-verified-native-song-with-resources <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <csv-directory> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-verified-native-song-with-resources-and-art <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <csv-directory> <art.png_ps4> <output-root>
```

The earlier `--assemble-song` commands remain available for transactions without native songdata.

## Transaction and outputs

The assembler validates `song.ini`, MIDI, MOGG, channel mix, chart/audio duration, the safe short name, and every selected native resource before publication. It writes under `songs/<shortname>.rb4pc-part`, requires the metadata and assembly short names to agree, validates every generated native artifact, and renames that directory to `songs/<shortname>` only after success. Any failure removes both staging and a partially published destination.

A schema-7 directory contains ten files:

- `notes.mid`, retained for the current independent runtime and provenance;
- `<shortname>.mogg` and `<shortname>.mogg.dta`, validated source audio and mix;
- `<shortname>.rbmid_pc`, generated deterministically and strictly reread through exact EOF;
- `<shortname>.moggsong_dta_pc` plus its conversion manifest, round-trip checked;
- `<shortname>.songdta_pc` plus its conversion manifest, semantically reread and field-compared;
- `<shortname>.rbsong`, parsed, serialized, hash-compared to its source, strictly reparsed, and checked byte for byte by the runtime;
- `session.json`, containing hashes for every required artifact and the source hashes.

Schema 8 adds `<shortname>.png_pc` and its conversion manifest. Schema 9 adds one or both observed optional rhythm tables (`gtrrhythm.csv_pc`, `gtrrhythm_mutes.csv_pc`); schema 10 combines them with artwork. Schemas 3/4 remain supported without songdata, schemas 5/6 without RBSong, and schemas 7/8 without CSV. Schemas 11–18 are the audio-audited equivalents of schemas 3–10; current complete-resource commands emit schema 17 without artwork or 18 with artwork. They add `<shortname>.native-audio.json`, bind its hash and source hashes, require `nativeAudioReady`, and independently recheck the MOGG/Ogg/mix structure during runtime resolution. The runtime rejects a missing, renamed, altered, structurally non-lossless, or source-hash-divergent RBSong. Unit coverage changes its first byte, proves rejection, restores it, and proves acceptance. A deliberately late artwork failure proves rollback also removes the staged RBSong.

## Evidence

The complete RBSong writer previously round-tripped all 68 strict local inputs and 3,032,047 bytes exactly; LibForge independently accepted all 68 outputs across resource versions 14–17 and entity versions 20/23/30.

For the integrated transaction, a real local `abcdefu` MIDI/MOGG/mix set plus explicit metadata and a preserved corpus RBSong produced a ten-file, 14,922,797-byte schema-7 directory. The source, output, and both manifest hashes were identical: `327ef39c607509ae64829be6752154175a884354b84b41aa7bc4776920e7d69a`. This is deliberately a transport test: the selected template is not asserted to be a semantically correct venue graph for `abcdefu`.

A schema-9 CLI transaction additionally preserved the paired `aintitfun` RBSong and both observed rhythm tables into a 12-file, 15,165,148-byte directory. Each CSV source, output, and manifest hash matched; LibForge independently recovered 54 headers and 377 rows from both published tables. The MIDI/audio remained the local `abcdefu` fixture, so this is again transport and transaction evidence, not cross-song semantic compatibility.
Version 0.5120.0 published the same resource set through the verified-audio route as a schema-17, 13-file, 15,166,255-byte directory. The staged audit decoded all 7,799,738 frames, mixed five stems, completed transport, and verified seek before publication. `rb4pc-song-verify` then independently resolved the manifest and completed 1,905 decode blocks, 657/657 autoplay hits, finite PCM, and gameplay transport. A changed report byte and a changed `decodedFrames` value were each rejected; restoring both restored successful verification.

Version 0.5320.0 adds `<shortname>.mogg.dta_dta_pc` and its conversion manifest to every new transaction. Schemas 19–26 correspond to feature schemas 3–10; schemas 33–34 correspond to audio-audited schemas 9–10. The runtime preserves support for schemas 0–18 and rejects reserved gaps 27–32. It validates source linkage, file and manifest hashes, plaintext/native semantic equality, exact canonical reserialization, and tampering. The real schema-33 `abcdefu` transaction publishes 15 files and 15,167,454 bytes; its DTB is 543 bytes with SHA-256 `9c62ebef3a6fe605e912d237b086def0bb8d9191c3fbc8db69b2c88c0ae0b3ed`, matching ForgeTool. Its generated archive verifies 15/15 records, HDR hash `a6040f6975f2c26e891c45a98b395f6e6c1ad902c4b8c526796dbf1d4cac15b6`, ARK hash `6c008e62ed077f4d8e13e49d3ad6db5a9209168f11d5e39aa0fa6b3db150ab1c`, and all 6/6 Forge custom required families.
Version 0.5600.0 moves new assembly to RBVR format `0x2f`: schemas 35–42 map feature schemas 3–10, while 49–50 are the verified-audio forms of 9–10. They require `rbmidFormat: 47` and strict claim/file agreement. Schemas 0–34 retain their prior RB4 contract. See [integrated RBVR song assembly](integrated-rbvr-song-assembly.md).

## Remaining boundary

`nativeConversionComplete` remains `false`. Song CSVs are optional in the measured corpus (58 of 76 song directories) and are preserved only when supplied. Semantic rhythm/venue authoring, native audio validation beyond the already recognized embedded-Ogg family, remaining artwork/resource families, final ARK/HDR installation assembly, and whole-song independent consumer validation remain unresolved. Existing sources are never overwritten.


Version 0.5680.0 adds generated-RBSong schemas 51–54 and verified-audio schemas 59–62. They map back to feature schemas 7–10, bind the v14/20 output to the assembled MIDI hash, and keep preserved-resource provenance distinct. See [integrated generated RBSong assembly](integrated-generated-rbsong-assembly.md).
