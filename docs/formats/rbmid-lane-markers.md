# RBMID lane-marker section

Version 0.2920.0 extends the strict native RBMID reader through lane-marker
matrices. Each playable-track slot contains a variable number of difficulty
arrays; every marker preserves start tick, end tick, and its literal lane mask.
The report records per-difficulty counts, first/last ticks, mask union, and all
distinct masks.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 68 readable RBVR files pass. Across 394 track slots, 383 contain zero
difficulty arrays and 11 contain exactly four. All 28 observed lane-marker
regions occur in the fourth array of those tracks. Per-file totals range from 0
to 10. Literal masks are `2`, `4`, `8`, `16`, `20`, and `24`. The next
trill-marker section begins at offsets 159 to 59,308.

The fourth-array concentration is structural evidence only. RB4PC does not name
it as a gameplay difficulty until the native records are correlated with the
matching standard MIDI charts. Region bounds are validated, but lane-mask
meanings remain literal in this milestone.