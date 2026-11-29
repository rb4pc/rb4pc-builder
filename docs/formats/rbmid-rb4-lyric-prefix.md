# RB4 native lyric-prefix writer

Version 0.3920.0 implements the first deterministic native RB4 serialization slice: bytes from the format word through the end of the per-track lyric tables, immediately before `DrumFills`.

## Command

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-lyric-prefix <output.bin>
```

The output is deliberately named as a binary prefix rather than an `rbmid_pc`: it is not a complete file and cannot be presented to a consumer yet. Existing output is never overwritten.

## Canonical rules

- Write little-endian format value `0x10`.
- Select supported playable tracks and canonicalize their order as `PART DRUMS`, `PART BASS`, `PART GUITAR`, `PART VOCALS`, `HARM1`, `HARM2`, `HARM3`.
- Write track constants `0/0/1` for drums, `2/2/0` for bass, `1/1/0` for guitar, and `3/3/0` for vocal/harmony tracks.
- Vocal lyric entries correspond one-to-one with authored notes 36–84 and are ordered by tick.
- Text metaevent type 5 replaces type 1 at the same tick, except bracketed authoring commands such as `[intense]`, which are excluded from the lyric table.
- Reject a vocal track when an authored note lacks a unique usable source token or when a tick/string/count cannot be represented safely.

## Byte verification

The writer generated all 68 prefixes in the independent ForgeTool RB4 oracle corpus. Every prefix length equals the parser-reported `drumFillsOffset`, and every byte matches the corresponding ForgeTool file. The verified total is 615,982 bytes with zero differences.

The implementation includes an in-memory regression fixture covering canonical track ordering, bracketed-command exclusion, lyric serialization, constants, and little-endian layout. The next serialization slice begins at the `DrumFills` track-count word; complete RB4 output remains disabled until every following section is written and independently validated.