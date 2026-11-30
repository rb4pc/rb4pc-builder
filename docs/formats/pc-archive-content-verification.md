# PC HDR/ARK content verification

Version 0.5200.0 strengthens `--build-pc-archive` from structural mount validation to source-to-archive content verification. After temporary ARK volumes and the version-10 HDR are atomically published, RB4PC remounts the set and checks every record against the source tree:

- the internal path must match exactly under `pc/songs_download/<shortname>/`;
- there can be no missing or unexpected source record;
- the recorded and source sizes must match;
- SHA-256 is recalculated directly over the record's ARK byte range and compared with the source-file SHA-256;
- the verified record count and byte total must equal the source population.

Any mismatch throws and prevents a successful verification result. Unit coverage changes the first byte of a generated ARK and proves that verification rejects it. The unchanged deterministic build still produces equal HDR and ARK hashes on repetition, and multi-volume output remains covered.

## Observed-family coverage

The verifier also compares the mounted paths with the v0.5160.0 reference census. This is a gap report, not a native-format requirement. It separately reports the 13 `universal-observed` extension families and the three `variable-observed` families; missing CSV, lipsync, or WAVE never causes a completeness failure.

The real schema-17 `abcdefu` transaction was packed into one 998-byte HDR and one 15,166,255-byte ARK. All 13 records and all payload bytes passed source-to-ARK hash verification. Five of the 13 universal-observed families were present: `.mogg`, `.moggsong_dta_pc`, `.rbmid_pc`, `.rbsong`, and `.songdta_pc`. The optional `.csv_pc` family was present. Eight reference families remained absent:

- `.dta_dta_pc`;
- `.fusion_dta_pc`;
- `.licks_pc`;
- `.mid_pc`;
- `.midisong_dta_pc`;
- `.midisong_pc`;
- `.multifusion_pc`;
- `.png_pc` (the schema-17 evidence transaction intentionally had no artwork).

The resulting HDR SHA-256 was `cf13aaf3d15680b342da458dbaef0d5d1bb93bdeb326ddc3627e285dfb8cee21`; the ARK SHA-256 was `bbc7ec5d67d228ffeffe5cf30f8389ef6278dcbfffe0e586d5f37cf1a2baf514`.

`nativeConversionComplete` remains `false`. Exact archive transport is now proven, but a structurally correct and byte-faithful archive is not yet proof that the complete song is accepted by the game. Version 0.5240.0 subsequently pins the narrower ForgeTool custom-package contract: only `.dta_dta_pc` is missing from its six unconditional families, while `.png_pc` is conditional and the six Fusion/compiled-MIDI/licks gaps belong only to the broader installed-song prevalence baseline.
