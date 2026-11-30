# Transactional native song assembly

Version 0.4600.0 integrates the verified native RB4 `rbmid_pc` writer into the
song-directory assembler. This is the first stage of whole-song conversion; it
is not yet a claim that every native song asset is generated.

```text
RB4PCBuilder.exe <notes.mid> --assemble-song <song.mogg> <song.mogg.dta> <output-root> <shortname>
RB4PCBuilder.exe <notes.mid> --assemble-song-with-art <song.mogg> <song.mogg.dta> <art.png_ps4> <output-root> <shortname>
```

## Transaction and outputs

The assembler validates the MIDI, MOGG, channel mix, chart/audio duration, and
safe short name before publication. It writes under
`songs/<shortname>.rb4pc-part`, validates every generated native artifact, and
renames that directory to `songs/<shortname>` only after success. A late artwork
conversion failure is covered by a rollback test proving that neither staging
nor final output remains.

The published directory currently contains:

- `notes.mid`, retained for the current independent runtime and provenance;
- `<shortname>.mogg` and `<shortname>.mogg.dta`, validated source audio and mix;
- `<shortname>.rbmid_pc`, generated deterministically and strictly reread through exact EOF;
- `<shortname>.moggsong_dta_pc` plus its conversion manifest, round-trip checked;
- optional `<shortname>.png_pc` plus its conversion manifest;
- `session.json` schema 3 (without art) or 4 (with art), containing hashes for every required artifact.

The runtime song-directory resolver independently rehashes the source and native
artifacts and strictly reparses the RBMID before marking native integrity valid.

## Independent evidence

A real local `abcdefu` MIDI/MOGG/mix set produced a seven-file, 14,888,413-byte
song directory. The generated 312,465-byte RBMID reached exact EOF in the strict
reader. ForgeTool 0.1.19 accepted it through `rbmid2mid`; the recovered MIDI SHA-256
was identical to the source (`7bda72ee22d12e861af3e220375572a470a8cc681c5ee0a9c21d6f88b16b3b88`).

## Remaining boundary

`nativeConversionComplete` remains `false`. General `songdta_pc`, `rbsong`,
`csv_pc`, native audio transformation, remaining artwork families, and final
ARK/HDR installation assembly still require their own verified writers and
whole-song consumer tests. Existing sources are never overwritten.
