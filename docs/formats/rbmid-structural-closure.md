# RBMID structural closure

Version 0.3360.0 completes the strict, read-only structural walk of native RBMID
for the available RBVR corpus. After embedded tracks, the reader validates the
final tick/revision discriminator, measure count, six unknown words, the
`finalTick - 1` invariant, four unknown floats, tempo/time-signature/beat arrays,
zero constant, optional Fuser branch, checked track-name array, and exact EOF.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 98 distinct readable installed payloads reach exact EOF with no trailing
bytes. They contain 8,237 tempo records, 402 time signatures, and 48,014 beat
records (11,955 nonzero downbeat flags). Every downbeat value is `0` or `1`.
Final ticks range from 29,761 to 702,722 and measure counts from 16 to 367.

Across this corpus, all six unknown words are zero and all four unknown floats
are `-1`. No `#REV`/Fuser-revision branch occurs, so that branch is implemented
from public structural evidence but remains locally unexercised. The checked
track-name arrays contain 1,122 names, exactly match embedded-track counts, and
are summarized without disclosing strings.

This closes the locally verifiable binary layout, not original engine semantics.
Literal unknown fields, event meanings, exhaustive enum coverage, RB4-only
variants, and writer correctness require independent paired evidence. Native
RBMID writing/conversion therefore remains disabled.