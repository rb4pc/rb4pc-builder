# Transactional native song assembly

Version 0.4960.0 integrates the verified lossless RBSong writer into the native-song transaction. It accepts a user-owned original or template and preserves it byte for byte; it does not claim semantic authoring of a new venue graph.

```text
RB4PCBuilder.exe <song.ini> --assemble-native-song <notes.mid> <song.mogg> <song.mogg.dta> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-art <notes.mid> <song.mogg> <song.mogg.dta> <art.png_ps4> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-rbsong <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-rbsong-and-art <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <art.png_ps4> <output-root>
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

Schema 8 adds `<shortname>.png_pc` and its conversion manifest. Schemas 3/4 remain supported without songdata, and schemas 5/6 without RBSong. The runtime rejects a missing, renamed, altered, structurally non-lossless, or source-hash-divergent RBSong. Unit coverage changes its first byte, proves rejection, restores it, and proves acceptance. A deliberately late artwork failure proves rollback also removes the staged RBSong.

## Evidence

The complete RBSong writer previously round-tripped all 68 strict local inputs and 3,032,047 bytes exactly; LibForge independently accepted all 68 outputs across resource versions 14–17 and entity versions 20/23/30.

For the integrated transaction, a real local `abcdefu` MIDI/MOGG/mix set plus explicit metadata and a preserved corpus RBSong produced a ten-file, 14,922,797-byte schema-7 directory. The source, output, and both manifest hashes were identical: `327ef39c607509ae64829be6752154175a884354b84b41aa7bc4776920e7d69a`. This is deliberately a transport test: the selected template is not asserted to be a semantically correct venue graph for `abcdefu`.

## Remaining boundary

`nativeConversionComplete` remains `false`. The required `csv_pc` relationship, semantic venue authoring, native audio transformation beyond the already valid embedded-Ogg family, remaining artwork/resource families, final ARK/HDR installation assembly, and whole-song independent consumer validation remain unresolved. Existing sources are never overwritten.