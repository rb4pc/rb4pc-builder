# RB4 native DrumFills-prefix writer

Version 0.3960.0 extends deterministic native RB4 serialization from the lyric tables through the complete per-track `DrumFills` section, ending exactly at `animationsOffset`.

## Command

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-drum-fill-prefix <output.bin>
```

The output remains an explicitly partial binary prefix, not a complete `rbmid_pc`. It is never overwritten and is not offered to a runtime or ForgeTool as a complete file.

## Verified encoding

For every canonical playable-track slot, MIDI notes 120–124 are grouped by start tick. Each group writes:

- one lane-marker record containing the start tick and bit `1 << (note - 120)` for every simultaneous marker;
- one fill record containing the same start tick, the greatest end tick in the group, and a boolean Big Rock Ending flag.

The per-track order remains `PART DRUMS`, `PART BASS`, `PART GUITAR`, `PART VOCALS`, `HARM1`, `HARM2`, `HARM3`. Empty slots write two zero counts. A region is a Big Rock Ending precisely when matching start/end geometry exists in all three of `PART DRUMS`, `PART BASS`, and `PART GUITAR`; therefore the shared region is flagged once in each present instrument slot.

Ticks, track counts, and event counts are rejected if they cannot be represented by the native 32-bit fields.

## Independent verification

The writer was compared against the independent ForgeTool 0.1.19 RB4 oracle corpus at the parser-reported `animationsOffset` boundary:

- 68/68 generated prefixes are byte-identical;
- 649,004/649,004 bytes match;
- 1,742/1,742 lane-marker records match;
- 1,742/1,742 fill records match;
- all three Big Rock Ending flags match.

`walkthisway` verifies the ordinary path with no BRE. `freewill`, the sole observed BRE song, verifies all three shared instrument flags. An in-memory regression fixture independently checks canonical slot order, lane-mask grouping, maximum group end tick, empty slots, and BRE replication.

The next bounded writer slice begins with the animation-track count. Complete-file output remains disabled until every later section has the same corpus-wide independent proof.