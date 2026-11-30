# Independent LibForge and ForgeTool validation

Version 0.5400.0 adds a reproducible validation gate that does not link LibForge into RB4PC or redistribute its binaries:

```powershell
.\tools\verify-libforge-song-package.ps1 `
  -PackageHeader <installed-song_pc.hdr> `
  -LibForgeDirectory <ForgeTool-directory> `
  -ReportPath <new-report.json>
```

The caller supplies their own ForgeTool directory. The script hashes the exact `DtxCS.dll`, `GameArchives.dll`, `MidiCS.dll`, `LibOrbisPkg.dll`, and `LibForge.dll` inputs, opens the HDR through `LibForge.Ark.Archive`, checks declared ARK sizes, and reads every record through its declared global offset and size. It requires exactly one compiled MOGG DTA, MOGG, moggsong, RBMID, RBSong, and songdata record. DtxCS parses both DTBs; LibForge parses songdata, RBMID, RBSong, and optional CSVs. LibForge has no MOGG decoder API, so its independent scope for MOGG is archive acceptance and bounded extraction; RB4PC's separate native-audio verifier remains the decoder evidence.

The JSON result explicitly labels its scope `tool-reader-acceptance-not-original-game-acceptance`. Missing, duplicate, out-of-bounds, or reader-rejected required records make the command fail after recording the rejection.

## Reproduced evidence

The local independent distribution reports ForgeTool and LibForge 0.1.19.0. On the installed schema-33 `abcdefu` package:

- ForgeTool `arkorder` opened the generated HDR and emitted all 15 paths and flags;
- ForgeTool `test` accepted the generated RBMID with `1 OK, 0 WARN, 0 ERROR`;
- ForgeTool `csv2txt` decoded 54 columns and 377 data rows;
- DtxCS accepted the compiled mix as unencrypted DTB v3 with three roots and moggsong as DTB v3 with two roots;
- LibForge accepted songdata (`shortname=abcdefu`, `songId=464000`), RB4 RBMID format 16 with seven lyric tracks and ten embedded MIDI tracks, RBSong resource version 17 with one inline layer, and both 54×377 CSV tables;
- every one of the 15 archive records was within a declared ARK range;
- the report reached all 6/6 required custom families with no missing or rejected family.

Flipping one byte at the compiled-DTB record offset produced `independentReaderComplete=false`, identified `compiledMoggDta` as rejected, and caused a non-successful verification. The untouched installed HDR remains SHA-256 `a6040f6975f2c26e891c45a98b395f6e6c1ad902c4b8c526796dbf1d4cac15b6`.

This is the strongest available independent tool-consumer evidence, but it is not evidence that an original Rock Band executable loads or plays the package. `nativeConversionComplete` remains `false` until that broader target-consumer boundary is proved.