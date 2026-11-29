# RB4 native DrumMixes-prefix writer

Version 0.4160.0 extends deterministic native RB4 serialization through the complete `DrumMixes` section, ending exactly at `gemTracksOffset`.

## Command

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-drum-mix-prefix <output.bin>
```

The result remains an explicitly partial, non-overwriting binary prefix rather than a complete `rbmid_pc`.

## Verified transformation

Every canonical playable-track slot writes exactly four difficulty lists. Only `PART DRUMS` carries events in the observed RB4 oracle.

A strict source metaevent of the form `[mix D value]`, where `D` is one character from 0 through 3, becomes one record in difficulty list `D`. The record preserves its tick and stores `value` literally, without the brackets, `mix` keyword, difficulty digit, or separating spaces. Events are ordered by tick and stable MIDI source order. Other text events are ignored; malformed strings beginning with the drum-mix prefix are rejected.

## Independent verification

Against the ForgeTool 0.1.19 RB4 oracle:

- 68/68 prefixes are byte-identical through `gemTracksOffset`;
- 695,474/695,474 bytes match;
- all 437 text events match in track slot, difficulty, tick, order, length, and bytes;
- every empty non-drum list and all four-list matrices match.

The regression fixture covers multiple events in one difficulty, tick sorting, all four difficulty indices, literal value retention, ignored unrelated commands, and empty canonical slots. The next writer slice begins with gem tracks; complete-file output remains disabled.