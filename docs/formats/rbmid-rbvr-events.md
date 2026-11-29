# RBMID RBVR-event block

Version 0.3280.0 extends the strict native RBMID reader through all eight arrays
in the RBVR-specific event block and its intervening zero constant. Arrays and
nested strings are bounded; stored strings are consumed but not reproduced in
reports. Literal unknown integers, bytes, seven-byte flag unions, tick ranges,
and string-diversity counts remain available as structural evidence.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 98 distinct readable installed payloads pass. The block contains 17,653
records: 188 public-tooling `beatmatchSections`, 1,266/1,087/1,289/5/576 records
in unknown arrays 1–5, 12,697 unknown ticks, and 545 unknown-6 records. Unknown-5
contains 1,398 nested strings. The seven-byte flag union in unknown-3 is `3`;
unknown-5's trailing byte uses only `0` and `1`; its leading unknown is always
`1` in observed records.

One unknown-1 record stores `startTick = endTick + 1`. The reader accepts this
single-tick reversed form as an observed encoding but rejects larger inversions;
the report counts it explicitly. This is not interpreted as a gameplay rule.
The following boundary is the embedded MIDI resource. RBMID writing and semantic
conversion remain disabled.