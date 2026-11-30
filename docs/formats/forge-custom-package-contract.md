# ForgeTool RBVR custom-package contract

Version 0.5240.0 separates official/DLC corpus prevalence from the smaller custom-package contract implemented by ForgeTool. This prevents the 13 `universal-observed` families in the v0.5160.0 installed-song census from being mistaken for unconditional custom-song requirements.

## Primary source boundary

The evidence is the pinned upstream LibForge/ForgeTool source at commit [`31208f52f6460e64bdf42893ed2157f895b0baae`](https://github.com/mtolly/LibForge/blob/31208f52f6460e64bdf42893ed2157f895b0baae/LibForge/ForgeTool/Program.cs), in the `con2rbvr`/`con2vr` branch. The local ForgeTool distribution identifies itself as file/product version 0.1.19 and its README points to the same upstream project. This milestone records the source behavior as an independent reference contract; it does not copy or link LibForge code into RB4PC.

For each converted song, the source unconditionally adds six record families:

1. `<shortname>.mogg.dta_dta_pc`, compiled from the source MOGG DTA with `DTX.ToDtb(..., 3, false)`;
2. `<shortname>.moggsong_dta_pc`;
3. `<shortname>.rbmid_pc`;
4. `<shortname>.rbsong`;
5. `<shortname>.songdta_pc`;
6. `<shortname>.mogg`.

It adds `<shortname>.png_pc` only when `AlbumArt` is enabled. It does not add the official-song `.fusion_dta_pc`, `.licks_pc`, `.mid_pc`, `.midisong_dta_pc`, `.midisong_pc`, or `.multifusion_pc` families in this custom conversion path. CSV, lipsync, and WAVE also do not belong to this unconditional six-family set.

## RB4PC coverage

The v0.5240.0 archive verifier now publishes two separate views:

- the v0.5160.0 installed-song prevalence baseline, retained as research evidence;
- the pinned Forge custom contract, with six required-source families and one conditional artwork family.

The real schema-17 `abcdefu` archive passes content verification and contains five of the six Forge custom families. Its only required-source gap is `.dta_dta_pc`; artwork is absent because this evidence transaction intentionally used schema 17 rather than the artwork schema 18. The schema-10 artwork fixture proves the conditional `.png_pc` branch is detected.

This sharply defines the next implementation target: a verified writer for the complete MOGG mix DTA record. RB4PC must not fill that slot with the plaintext `.mogg.dta`, and it must not copy a record from another song. Generation must be supported by byte-level format evidence and independent consumer validation.

`nativeConversionComplete` remains `false`. The ForgeTool custom contract is a reference for package composition, not proof that the generated package is accepted by Rock Band VR or a complete Rock Band 4 PC runtime.


## Integrated result (v0.5320.0)

The native MOGG DTA writer is now part of transactional assembly and runtime validation. The real schema-33 `abcdefu` HDR/ARK contains all six required families, verifies all 15 source records by path, size, and SHA-256 through the mounted archive, and reports no missing Forge custom required family. This closes the composition gap only; acceptance by an independent target game consumer and final installation remain required before `nativeConversionComplete` can become true.
