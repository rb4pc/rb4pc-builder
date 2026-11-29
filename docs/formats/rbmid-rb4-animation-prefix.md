# RB4 native animation-prefix writer

Version 0.4000.0 extends deterministic native RB4 serialization through the animation section, ending exactly at `proMarkersOffset`.

## Command

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-animation-prefix <output.bin>
```

The result remains an explicitly partial, non-overwriting binary prefix and is not labeled as a complete `rbmid_pc`.

## Format-specific canonical rule

The independent ForgeTool 0.1.19 RB4 writer emits an animation-track count of zero in all 68 oracle files. This remains true for `livinonaprayer2` and `throughthefireandflames`, whose source MIDI files contain literal `PART KEYS_ANIM` track names. RB4PC therefore writes a single little-endian zero count for canonical RB4 output rather than copying the non-empty RBVR-only animation representation.

This is a format-specific writer rule. The strict reader continues to retain and report non-empty installed RBVR animation tracks without reinterpreting or discarding them.

## Independent verification

Across the 68-file ForgeTool RB4 oracle:

- 68/68 prefixes are byte-identical through `proMarkersOffset`;
- 649,276/649,276 bytes match;
- all 68 animation sections contain zero tracks and zero events;
- both source-MIDI files carrying keys-animation names still match the canonical empty RB4 encoding.

An in-memory regression fixture verifies the exact four-byte extension. The next writer slice begins with the pro-marker track count; complete-file output remains disabled.