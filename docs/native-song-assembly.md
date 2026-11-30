# Transactional native song assembly

Version 0.4640.0 integrates the verified `song.ini` to `songdta_pc` writer into the native song transaction introduced in v0.4600.0. This is a larger verified portion of whole-song conversion; it is not yet a claim that every native song asset is generated.

```text
RB4PCBuilder.exe <song.ini> --assemble-native-song <notes.mid> <song.mogg> <song.mogg.dta> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-art <notes.mid> <song.mogg> <song.mogg.dta> <art.png_ps4> <output-root>
```

The earlier `--assemble-song` commands remain available for transactions without native songdata.

## Transaction and outputs

The assembler validates `song.ini`, MIDI, MOGG, channel mix, chart/audio duration, and the safe short name before publication. It writes under `songs/<shortname>.rb4pc-part`, requires the metadata and assembly short names to agree, validates every generated native artifact, and renames that directory to `songs/<shortname>` only after success. A late artwork-conversion failure is covered by a rollback test proving that neither staging nor final output remains.

A schema-5 directory without artwork contains nine files:

- `notes.mid`, retained for the current independent runtime and provenance;
- `<shortname>.mogg` and `<shortname>.mogg.dta`, validated source audio and mix;
- `<shortname>.rbmid_pc`, generated deterministically and strictly reread through exact EOF;
- `<shortname>.moggsong_dta_pc` plus its conversion manifest, round-trip checked;
- `<shortname>.songdta_pc` plus its conversion manifest, semantically reread and field-compared;
- `session.json`, containing hashes for every required artifact and the source `song.ini` hash.

Schema 6 adds `<shortname>.png_pc` and its conversion manifest. Schemas 3/4 remain supported for older transactions without songdata. The runtime independently rehashes all declared artifacts, requires the songdata payload to be exactly 1202 bytes, and rejects altered songdata or manifests. The assembler additionally rereads the native record and compares its complete metadata model before publication.

## Independent evidence

A real local `abcdefu` MIDI/MOGG/mix set plus explicit metadata produced a nine-file, 14,890,532-byte song directory. The generated 312,465-byte RBMID reached exact EOF in the strict reader. ForgeTool 0.1.19 accepted it through `rbmid2mid`; the recovered MIDI SHA-256 was identical to the source (`7bda72ee22d12e861af3e220375572a470a8cc681c5ee0a9c21d6f88b16b3b88`). Independent `LibForge.SongDataReader` parsing of the generated 1202-byte songdata recovered type 11, song ID 464000, short name `abcdefu`, length 176865 ms, and preview 0–30000 ms.

## Remaining boundary

`nativeConversionComplete` remains `false`. `rbsong`, `csv_pc`, native audio transformation beyond the already valid embedded-Ogg family, remaining artwork/resource families, and final ARK/HDR installation assembly still require verified writers and whole-song consumer tests. Existing sources are never overwritten.