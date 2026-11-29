# RBMID pro-marker section

Version 0.2880.0 extends the strict native RBMID reader through every per-track
pro-marker record:

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

Each record stores a tick and a 32-bit flag value. The report preserves marker
counts, first/last ticks, the bitwise union, every distinct literal flag, and two
still-unknown trailing integers for each playable-track slot. Array counts are
bounded by both the lyric-track count and remaining bytes.

All 68 readable RBVR files pass. The corpus contains 2,709 markers; per-file
counts range from 3 to 183. Observed literal flags are `0`, `4`, `8`, `12`, `16`,
`20`, `24`, and `28`. All 394 observed track records store `0/0` in the two
unknown trailing fields. The verified lane-marker section begins at offsets 147
to 59,216.

The flag values are reported as evidence, not promoted to gameplay semantics.
Although public tooling labels some bits as pro-drum colors, RB4PC retains the
literal bitfields until matching MIDI correlation independently verifies their
use in this corpus.