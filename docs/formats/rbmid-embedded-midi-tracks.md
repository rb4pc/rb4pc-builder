# RBMID embedded MIDI tracks

Version 0.3320.0 extends the strict native RBMID reader through the embedded MIDI
resource header, every track's fixed-width event stream, and its following string
pool. Event ticks must be monotonic; text indices must resolve inside the track's
pool; event kinds outside the public format evidence are rejected. String values
are consumed but never reproduced in reports.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 98 distinct readable installed payloads pass. The corpus contains 1,122
embedded MIDI tracks and 2,866,988 events, including 119,289 text events. String
pools contain 119,290 entries, summarized as counts and per-track diversity only.
Per-file track counts range from 7 to 19 and event totals from 1,924 to 104,910.

Observed event kinds are literal `1, 2, 4, 8`. Channel-message type nibbles are
`8, 9, 11, 12, 14`, and text subtypes are `1, 2, 3, 5`. Every track header byte
is `1`; the adjacent signed field uses `-1` through `6` with some gaps depending
on the file. These are corpus distributions, not exhaustive engine enums. The
reader reports the exact start of the following global MIDI timing tables.

Version 0.4480.0 adds deterministic RB4 serialization of the embedded resource. Across the independent 68-file ForgeTool RB4 oracle, all 777 tracks, 2,103,299 events, 81,512 strings, and 34,853,760 cumulative bytes match through `midiTimingOffset`. See [the native RB4 embedded-MIDI-prefix writer](rbmid-rb4-embedded-midi-prefix.md). Complete native writing remains disabled.