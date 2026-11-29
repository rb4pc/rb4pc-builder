# RBMID drum-mix section

Version 0.3000.0 extends the strict native RBMID reader through per-track,
per-difficulty drum-mix text events. Each event is bounds-checked as a tick plus
length-prefixed string. Reports intentionally expose counts, tick ranges, and
text diversity only; they do not reproduce user-owned event strings.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 68 readable RBVR files pass. Every one of the 394 track slots contains four
difficulty lists. Of those slots, 326 are empty. The corpus contains 437 events,
with per-file totals from 4 to 31. Forty-two nonempty slots use one distinct
text value, 12 use two, 13 use three, and one uses four. The gem-track section
begins at offsets 271 to 59,564.

The four-list shape is verified, but difficulty names and drum-mix consumer
behavior remain evidence questions. Original strings are consumed for strict
bounds validation and diversity measurement but omitted from reports.