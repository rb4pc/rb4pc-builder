# RBMID trill-marker section

Version 0.2960.0 extends the strict native RBMID reader through nested
trill-marker matrices. Each marker preserves its bounded start/end ticks and two
signed fret values; reports expose per-difficulty counts and distinct values
without naming their gameplay meaning.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 68 readable RBVR files pass. Of 394 playable-track slots, 392 have no
difficulty arrays. Two have exactly four arrays and each stores one marker in
the fourth array (`0/0/0/1`). The entire corpus therefore contains only two
trill regions, both with literal first/second fret values `3/4`. The drum-mix
section begins at offsets 171 to 59,344.

This small sample proves the observed storage shape but is insufficient to
generalize valid fret ranges or original consumer behavior. RB4PC validates
region ordering and retains the values literally.