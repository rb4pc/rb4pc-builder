# RBMID overdrive/solo section matrices

Version 0.3080.0 extends the strict native RBMID reader through the nested
section matrices that public tooling calls overdrive/solo sections. RB4PC
preserves type indices literally and validates each start/length tick range.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 68 readable RBVR files pass. Every one of 394 track slots contains four
difficulty arrays, and every difficulty contains six type arrays. The corpus
contains 13,028 regions: 12,772 at type index 0 and 256 at type index 1; indices
2–5 are empty throughout the observed corpus. Per-file totals range from 0 to
560. The vocal-track section begins at offsets 46,377 to 667,682.

The index distribution agrees with the public overdrive/solo label but remains
reported numerically until matching-MIDI correlation independently verifies
consumer semantics and difficulty ordering.
## RB4 writer verification

Version 0.4280.0 independently confirms the semantic labels against ForgeTool 0.1.19 and matching MIDI: note 116 produces type 0 overdrive regions, while note 103 produces type 1 solo regions for instrument tracks. The canonical writer repeats each track's section collections across four difficulty slots and leaves types 2–5 empty. All 68 RB4 prefixes match ForgeTool byte-for-byte through `vocalTracksOffset`; see [the native RB4 section-prefix writer](rbmid-rb4-section-prefix.md).