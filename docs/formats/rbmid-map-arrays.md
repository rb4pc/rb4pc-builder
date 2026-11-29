# RBMID map arrays

Version 0.3200.0 extends the strict native RBMID reader through the three nested
per-track arrays labeled `HandMaps`, `GuitarLeftHandPos`, and `StrumMaps` by
public tooling. Each outer array is bounded by the decoded lyric-track count;
inner records are bounds-checked, and all stored float times and lengths must be
finite. Position, map-code, and unknown-byte values remain literal.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 98 distinct readable installed payloads pass. Every outer array contains the
same number of slots as the lyric-track array: 567 slots per array across the
corpus. The observed payloads contain 1,195 hand-map events, 25,392 left-hand
position records, and 76 strum-map events. Per-file maxima are 143, 1,190, and 2
respectively.

Observed hand-map codes are `0, 2, 3, 4, 5, 7, 8, 9`; strum-map codes are
`0, 1, 2`. Left-hand positions range from `0` to `19`, and every observed
unknown byte is zero. These distributions do not prove exhaustive engine enums
or semantics. Reports expose only structural summaries and the exact beginning
of the following markup arrays. Native RBMID writing remains disabled.