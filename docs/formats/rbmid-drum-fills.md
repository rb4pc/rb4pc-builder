# RBMID drum-fill section

Version 0.2800.0 extends the bounded native RBMID reader beyond the lyrics
prefix and through every per-track `DrumFills` record. The same inspection
command now reports both sections and the exact start of the animation section:

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

For each playable-track slot, the parser validates and counts:

- lane markers containing a tick and lane bitfield;
- fill regions containing start tick, end tick, and a boolean Big Rock Ending
  flag;
- non-decreasing region bounds (`endTick >= startTick`);
- the first and last observed tick.

Every array count is checked against both the playable-track bound inherited
from the lyrics prefix and the number of bytes remaining. The reader rejects a
non-boolean Big Rock Ending flag and never modifies the source file.

## Corpus result

All 68 readable RBVR files pass the extended parser. Their drum-fill array
counts match the same 2–8 playable-track distribution measured in the lyrics
prefix. The corpus contains 1,742 lane markers and 1,742 fill regions, including
three regions whose flag identifies a Big Rock Ending. The verified animation
section begins between byte offsets 83 and 27,737, depending on the file.

These counts establish storage and bounds, not gameplay or scoring behavior.
Animation events and all later RBMID sections remain outside this milestone.