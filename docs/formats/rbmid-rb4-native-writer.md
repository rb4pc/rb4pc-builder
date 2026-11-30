# Complete native RB4 `rbmid_pc` writer

Version 0.4520.0 closes the deterministic clean-room RB4 writer from standard MIDI through exact end of file. The output is a complete native `rbmid_pc`, not a prefix or Builder-only variant.

## Final timing and closure

After the embedded MIDI resource, the writer reproduces ForgeTool's final tick, internal measure list count, six zero words, `finalTick - 1`, four `-1.0` floats, tempo records, time signatures with measure indices, BEAT note 12/13 records, trailing zero, and checked track-name array. All counts, indices, ticks, and narrowed fields are range-checked. Existing output is never overwritten.

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-native <new-output.rbmid_pc>
```

## Verification gates

The complete 68-song ForgeTool RB4 oracle proves:

- 68/68 newly generated files are byte-identical to ForgeTool 0.1.19 output through exact EOF;
- all 35,217,006 bytes match;
- every generated file passes the independent strict RB4PC reader through exact EOF;
- repeated generation is deterministic;
- ForgeTool 0.1.19 independently accepts a Builder-generated file with both `rbmid2mid` and `reprocess`, returning success for each;
- the ForgeTool-reprocessed result passes the strict RB4PC reader again.

This proves native compatibility for the verified standard-MIDI input family represented by the oracle. It does not claim every unobserved RB4, RBVR, Fuser, malformed, or proprietary engine variant, and it does not distribute any copyrighted song data.