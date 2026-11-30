# Per-song asset completeness evidence

Version 0.5160.0 extends `--scan-custom-songs` with a read-only, per-extension completeness audit. The population is deliberately limited to packages whose version-10 HDR, declared single ARK name, archive presence, and declared archive size already pass the existing readiness gate. A decoded header without its matching usable archive is still listed per song, but it cannot influence prevalence.

The local Rock Band VR installation contains 23 non-main song HDRs. Twenty-two have usable matching archives and form the audited population; one orphan/incomplete package is excluded. Across the 22 ready packages, the audit measured 5,200 HDR records and 16 extension families.

## Observed prevalence

| Extension family | Songs present | Total records | Per-song range | Evidence class |
|---|---:|---:|---:|---|
| `.csv_pc` | 11/22 | 11 | 0–1 | variable-observed |
| `.dta_dta_pc` | 22/22 | 44 | 2 | universal-observed |
| `.fusion_dta_pc` | 22/22 | 51 | 2–6 | universal-observed |
| `.licks_pc` | 22/22 | 22 | 1 | universal-observed |
| `.lipsync_pc` | 8/22 | 8 | 0–1 | variable-observed |
| `.mid_pc` | 22/22 | 1,624 | 73–79 | universal-observed |
| `.midisong_dta_pc` | 22/22 | 1,639 | 74–80 | universal-observed |
| `.midisong_pc` | 22/22 | 1,622 | 73–79 | universal-observed |
| `.mogg` | 22/22 | 22 | 1 | universal-observed |
| `.moggsong_dta_pc` | 22/22 | 22 | 1 | universal-observed |
| `.multifusion_pc` | 22/22 | 44 | 2 | universal-observed |
| `.png_pc` | 22/22 | 22 | 1 | universal-observed |
| `.rbmid_pc` | 22/22 | 22 | 1 | universal-observed |
| `.rbsong` | 22/22 | 22 | 1 | universal-observed |
| `.songdta_pc` | 22/22 | 22 | 1 | universal-observed |
| `.wav` | 1/22 | 3 | 0–3 | variable-observed |

`universal-observed` means only that every ready package in this measured corpus contains the family. It is not a claim that the native format or game requires that family. Likewise, `variable-observed` establishes that a family cannot be made an unconditional assembly requirement from this corpus. In particular, CSV and lipsync assets are optional in these packages.

The JSON report records every package's exact extension counts and the aggregate population, totals, minima, maxima, and evidence class. This gives the later complete-song assembler a reproducible basis for separate required, optional, and still-unknown policies without guessing semantics from filenames.

`nativeConversionComplete` remains `false`: the audit identifies the remaining families but does not create their payloads, prove their semantics, install them into final HDR/ARK output, or validate a whole generated song in an independent game consumer.
