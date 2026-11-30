# Native Forge-compatible RBSong writer

Version 0.5640.0 adds a deterministic standalone RBSong authoring path:

```text
RB4PCBuilder.exe <input.mid> --write-forge-rbsong <new-output.rbsong>
```

The writer implements the bounded custom-song contract observed in the pinned LibForge/ForgeTool commit `31208f52f6460e64bdf42893ed2157f895b0baae`. It creates resource version 14/entity version 20, the canonical root metadata and venue components, MIDI-derived player-intensity tracks, and the 18 default venue tracks used by `con2rbvr`.

## Independent oracle

The real ForgeTool-generated package `o161437539_thememoryremain` supplied a 562,574-byte RBVR RBMID and a 9,491-byte RBSong. ForgeTool recovered the standard MIDI from the RBMID. The pinned LibForge `RBSongConverter.MakeRBSong` was then invoked independently with the observed default metadata and produced:

- 9,491 bytes;
- SHA-256 `8477196eced23483a91c29f16000d14ce80716fa25a5cddc68e87d453842b97f`;
- byte-for-byte equality with the package RBSong.

RB4PC's new native writer produced the same 9,491 bytes and SHA-256. ForgeTool 0.1.19 reported `1 OK, 0 WARN, 0 ERROR`; its `rbsong2rbsong` rewrite also retained the exact size and hash.

For the local `abcdefu` MIDI, RB4PC generated a 9,517-byte resource with SHA-256 `0aa1451b5ad0286d9a6b2494fc2c62967cb1438074ee0d3782636f2c7dc77e77`. ForgeTool accepted it without warnings. Its 40 venue keys all map to MIDI ticks, none lie outside the MIDI timeline, and all 40 coincide with source MIDI text-event ticks.

## Safety and coverage

Publication uses an isolated `.rb4pc-part` file, strict reparsing, exact reserialization, no overwrite, and cleanup on failure. Automated tests cover deterministic bytes, version 14/20 shape, dynamic intensity extraction, the 18 fixed venue tracks, strict round-trip, and overwrite rejection.

This is a clean native writer for ForgeTool's custom-song RBSong family, not a general writer for every official RB4/RBVR venue graph. It intentionally does not reproduce unverified renderer semantics, non-empty modern version-17 structures, manual cameras, lipsync, or arbitrary property families. It is standalone in v0.5640.0; transactional assembly integration and manifest binding are the next milestone. `nativeConversionComplete` remains `false`.