# Template-free song installation

Version 0.5760.0 extends the transactional installation gate to the six-family package produced without CSV templates.

The automated test builds a production archive from a generated-RBSong song directory, requires exactly six records and all 6/6 Forge custom core families, installs its HDR and ARK into an isolated target, rescans `ready=true` and `coreComplete=true`, verifies that no `.csv_pc` record appeared, compares installed HDR/ARK SHA-256 values with their sources, and requires a repeated installation to fail without overwrite.

## Reproduced real-song evidence

The real `abcdefu` package installed two files and 14,840,160 bytes. The installed HDR remained SHA-256 `3f2e3abc5902e8cebed78dea801a251a135ee50dd5a1b1c45ecc4a4ff8cca76e`; the ARK remained `621fa3aee07732b9ebbc2e578e756b8949fc4261a6fb39783f0977f7d7d32897`. Post-install scanning reports one ready/core-complete song and exactly the six expected extensions. A second installation is refused. ForgeTool enumerates all six installed paths, and the independent LibForge gate again reports bounded records, no missing family, and `independentReaderComplete=true` from the installed copies.

This proves safe local publication, collision refusal, hash preservation, post-install catalog completeness, and independent tool-reader acceptance. It still does not prove that an original Rock Band executable accepts or plays the package, so `nativeConversionComplete` remains `false` and no GitHub Release is published.