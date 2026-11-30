# Production PC song-package profile

Version 0.5440.0 separates development evidence from the assets presented to a native consumer:

```text
RB4PCBuilder.exe <assembled-song-directory> --build-pc-production-archive <output-directory> <shortname> [max-ark-bytes]
```

The production allowlist contains exactly these root-level inputs when present:

- required: `<shortname>.mogg`, `<shortname>.mogg.dta_dta_pc`, `<shortname>.moggsong_dta_pc`, `<shortname>.rbmid_pc`, `<shortname>.rbsong`, and `<shortname>.songdta_pc`;
- conditional: `<shortname>.png_pc`;
- optional preserved rhythm resources: `gtrrhythm.csv_pc` and `gtrrhythm_mutes.csv_pc`.

`notes.mid`, plaintext `<shortname>.mogg.dta`, `session.json`, native-audio reports, and every conversion manifest remain in the assembled evidence directory but are not written into the production HDR/ARK. Nested and unrecognized files are also excluded. Development `--build-pc-archive` remains available for complete source-to-archive evidence.

The builder still stages all ARK volumes and the HDR, mounts every record, verifies every selected source path, size, and SHA-256 against its ARK range, requires all six Forge custom families, and removes all outputs if a required family is missing or any verification fails.

## Evidence

The real schema-33 `abcdefu` source produces one 624-byte HDR and one 15,104,113-byte ARK with eight records: six required families plus two CSVs. HDR SHA-256 is `179d91be4ca6b9bd421515e9e458bae0a35a7b237a3ec52faa65f6f4efab454d`; ARK SHA-256 is `71eab1989e8eacfc58dae3897eb4fdc9a8cdd4129ef4889e858da42176a969a2`. All eight source records pass range-hash verification.

ForgeTool 0.1.19 opens the minimized HDR and emits exactly eight arkorder lines. The independent LibForge gate reports all records bounded and all 6/6 required readers accepted. Transactional installation publishes 15,104,737 total HDR/ARK bytes and rescans the installed song as `ready=true`, `coreComplete=true`, with no JSON, plaintext DTA, or source MIDI record. Building production output from an incomplete native-only fixture is rejected and leaves the output directory empty.

This profile removes development-only records but does not yet prove original-game acceptance. `nativeConversionComplete` remains `false`.

## Forge-layout alignment (v0.5480.0)

Production records now follow ForgeTool native-family order, use sentinel flags, and publish the Forge-flat MurmurHash3 x86-32 table. The deterministic per-short-name GUID replaces the earlier global constant. Payload size remains 15,104,113 bytes, but order changes the ARK hash to `664f6b485ea6cfd95bc4e26c3d5d98741becb44182c42e90e4cec71ef6d41794`; the HDR is `b3c7132aad145fdd7b16ed2111e9260f4eec9421046a51fa2d1b184e8008ac04`. ForgeTool and the independent reader gate accept the rebuilt package.

## Template-free core package

Version 0.5720.0 confirms that the six-family Forge custom core is independently readable without either optional CSV. Use `--assemble-verified-native-song-with-generated-rbsong-no-csv` when no matching user-owned table exists; do not reuse a table from another song. See [optional CSV and template-free song package](optional-csv-song-package.md).