# RBMID animation section

Version 0.2840.0 extends the strict, read-only native RBMID parser through the
animation section:

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

The previous `--inspect-prefix` spelling remains accepted for compatibility,
but the report now covers multiple complete sections. For each animation track,
the parser retains the track name and three unknown integer fields and measures
events containing start milliseconds, start tick, two 16-bit durations, a key
bitfield, an unknown integer, and an unknown 16-bit value. Counts are bounded by
remaining bytes, and non-finite start times are rejected.

## Corpus result

All 68 readable RBVR files pass. Sixty-six files have no animation tracks. Two
files have two tracks each, named `PART KEYS_ANIM_LH` and `PART KEYS_ANIM_RH`,
for 2,824 events total. The four observed tracks share one stable combination
of the three track-level unknown fields: `1/120/120`.

The parser now identifies the pro-marker section at offsets ranging from 87 to
58,516 bytes. These measurements establish layout and literal values only; they
do not assign skeletal, hand, or rendering semantics to event bitfields or
unknown fields.