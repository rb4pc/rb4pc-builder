# RBMID markup arrays

Version 0.3240.0 extends the strict native RBMID reader through the six ordered
markup arrays labeled by public tooling as three solo-note lists, two loop lists,
and one chord list. Tick intervals are validated, nested chord-value arrays are
bounded, and literal note-offset/pitch values are summarized without assigning
engine behavior.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 98 distinct readable installed payloads pass. The six arrays contain 13,324
records total. `soloNotes1` contributes 755 records across 63 files, `chords1`
contributes 11,931 records in all 98 files with 40,383 nested values, and
`soloNotes3` contributes 638 records across 56 files. `loop1`, `soloNotes2`, and
`loop2` are empty throughout this corpus.

Literal values observed in `soloNotes1` range from `0` to `10`; `soloNotes3`
uses `0–3, 5–9`; chord nested values use `0–11`. These distributions are not
promoted to exhaustive enums or gameplay meanings. Reports identify the exact
start of the following RBVR-event block.

Version 0.4440.0 adds deterministic RB4 serialization for all six arrays. Across the independent 68-file ForgeTool RB4 oracle, all 9,288 records, 27,801 chord pitches, and 17,187,907 cumulative bytes match through `vrEventsOffset`. See [the native RB4 markup-prefix writer](rbmid-rb4-markup-prefix.md). Complete native writing remains disabled.