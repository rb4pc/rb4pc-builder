# Integrated generated RBSong assembly

Version 0.5680.0 selects the verified Forge-compatible RBSong writer inside transactional native-song assembly. The new CLI paths are:

```text
RB4PCBuilder.exe <song.ini> --assemble-native-song-with-generated-rbsong <notes.mid> <song.mogg> <song.mogg.dta> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-verified-native-song-with-generated-rbsong <notes.mid> <song.mogg> <song.mogg.dta> <csv-directory> <output-root>
RB4PCBuilder.exe <song.ini> --assemble-verified-native-song-with-generated-rbsong-and-art <notes.mid> <song.mogg> <song.mogg.dta> <csv-directory> <art.png_ps4> <output-root>
```

Generated-resource schemas 51–54 and verified-audio schemas 59–62 bind the resource to the assembled MIDI SHA-256 and declare the bounded `forge-custom-v14-20` contract. Runtime resolution requires the schema, provenance, MIDI hash, filename, content hash, parsed resource/entity versions, at least one instrument-intensity track, the 18 default venue tracks, and lossless byte reserialization to agree. A preserved user-owned RBSong remains a separate supported path for other observed families.

## Reproduced real-song evidence

The verified `abcdefu` transaction produced schema 61 and generated the song-specific 9,517-byte RBSong with SHA-256 `0aa1451b5ad0286d9a6b2494fc2c62967cb1438074ee0d3782636f2c7dc77e77`, identical to the standalone output already accepted by ForgeTool. Whole-song verification decoded 7,799,738 frames in 1,905 blocks and completed 657/657 autoplay hits. Its production archive contains eight records and 15,081,607 payload bytes; direct remount verified all eight records. The independent LibForge gate accepted DTB v3 mix and moggsong, songdata, RBVR-format-47 RBMID, version-14 RBSong, both 54×377 CSVs, and the bounded MOGG record, reaching 6/6 required families with `independentReaderComplete=true`.

Automated coverage also changes the generated-resource contract in `session.json` and requires runtime rejection, then restores and revalidates the transaction. Staging and publication retain the existing no-overwrite and rollback guarantees.

This proves deterministic custom-song-family authoring and independent tool-reader acceptance. It does not prove original Rock Band target acceptance, general official-song venue semantics, or native CSV authorship. Therefore `nativeConversionComplete` remains `false` and no GitHub Release is published.