# RBMID global and timing fields

Version 0.3160.0 extends the strict native RBMID reader from vocal tracks through
the fixed global values, bounded tick/float and vocal-range arrays, global HOPO
threshold, track count, final/RBVR ticks, zero byte, and preview interval. The
next reported boundary is the hand/strum-map section.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

The complete installed corpus now contains 98 distinct readable RBMID payloads,
and all 98 pass. Integer constants `1` and `-1`, float `100`, and the trailing
zero byte are invariant. The stored playable-track count equals the decoded
lyric-track count in every file. HOPO threshold is `170` in 97 files and `90` in
one.

The first auxiliary array is empty in 93 files, has one tick/float record in
four, and has two in one (six records total). Vocal-range arrays contain one
record in 93 files, two in four, and three in one (104 records total). Final
event ticks range from 20,280 to 702,721; the RBVR-only tick ranges from 18,720
to 696,480. Preview endpoints are finite and ordered; 15 files store `0/0`.

Reports retain literal field values and structural ranges. Names derived from
public tooling are evidence labels rather than claims about original engine
consumer behavior. Reading remains strict and read-only; no native writer or
conversion path is enabled.
## RB4 writer verification

Version 0.4360.0 reproduces the canonical RB4 global block from matching MIDI, including the nine no-vocal range sentinels, previews, final `EVENTS` ticks, and fixed fields. All 68 prefixes and 16,671,344 cumulative bytes match ForgeTool through `mapsOffset`; see [the native RB4 global-fields-prefix writer](rbmid-rb4-global-prefix.md).