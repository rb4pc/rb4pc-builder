# Optional CSV and template-free song package

Version 0.5720.0 adds a verified-audio assembly path that does not require preserved `csv_pc` files:

```text
RB4PCBuilder.exe <song.ini> --assemble-verified-native-song-with-generated-rbsong-no-csv <notes.mid> <song.mogg> <song.mogg.dta> <output-root>
```

This boundary follows the measured evidence instead of manufacturing rhythm-table values. The local corpus contains a song CSV in 58 of 76 song directories and 58 `gtrrhythm.csv_pc` inputs reduce to 45 distinct hashes. Their 54-column rows describe a Fusion guitar-rhythm library rather than a universal direct MIDI serialization. The pinned ForgeTool custom-package contract requires compiled MOGG DTA, MOGG, moggsong, RBMID, RBSong, and songdata; CSV is optional. Consequently, RB4PC neither copies an unrelated template nor claims a semantic CSV author when no source is supplied.

## Reproduced evidence

The real `abcdefu` transaction emitted schema 59 with zero CSV files. Whole-song verification decoded 7,799,738 frames in 1,905 blocks and completed 657/657 autoplay hits. The production archive contains exactly the six required records and 14,839,674 payload bytes. All six remounted with matching source hashes. ForgeTool 0.1.19 opened the HDR and listed exactly those six paths. The independent DtxCS/LibForge gate accepted both DTB v3 files, songdata, RBVR-format-47 RBMID, version-14 RBSong, and the bounded MOGG record with no missing family and `independentReaderComplete=true`.

Preservation remains available when a user owns a matching CSV resource. Semantic creation remains disabled until its row values can be derived and checked independently. This milestone proves a template-free Forge custom core package, not original-game acceptance, so `nativeConversionComplete` remains `false` and no GitHub Release is published.