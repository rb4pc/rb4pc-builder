# RBMID vocal tracks

Version 0.3120.0 extends the strict native RBMID reader through the complete
vocal-track array. The reader bounds every nested array, validates booleans,
finite time values, ordered freestyle regions, MIDI-note limits, tick-range
overflow, phrase constants, and reserved note flags. It consumes lyric strings
but reports only counts and diversity so inspection output does not reproduce
user-owned lyrics.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 68 readable RBVR files pass. The corpus has 65,673 vocal notes: 22 files
store one vocal track, seven store three, and 39 store four. Per-file note totals
range from 0 to 3,075. The observed tracks also contain 2,291 percussion ticks
and 4,550 freestyle regions. Phrase-marker arrays and hidden-lyric flags are
empty throughout this corpus; all observed phrase padding is zero. These absences
are documented observations, not claims that the format cannot store them.

Reports expose structural counts, tick and MIDI-note ranges, flag totals, and the
exact start of the following global-fields block. Stored lyrics and unverified
vocal gameplay meanings remain deliberately undisclosed/unassigned. The global
fields begin at offsets 46,401 to 786,647 in the observed corpus.