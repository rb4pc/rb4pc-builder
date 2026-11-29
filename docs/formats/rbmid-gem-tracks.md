# RBMID gem-track section

Version 0.3040.0 extends the strict native RBMID reader through the central gem
tracks. Each difficulty list preserves its preceding unknown 32-bit word and
each gem is validated as start milliseconds/tick, 16-bit durations, lane
bitfield, boolean HOPO/no-tail flags, and pro-cymbal field. Reports aggregate
literal values without yet converting them into gameplay objects.

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-structure <report.json>
```

All 68 readable RBVR files pass. Every one of 394 track slots contains four
difficulty lists. The corpus contains 560,542 gems, from 2,070 to 27,381 per
file. All 1,576 per-difficulty unknown words are `170`, and every track-level
HOPO threshold is also `170`. There are 18,505 HOPO flags and 537,247 no-tail
flags.

Observed lane unions are `0`, `5`, `15`, `29`, `31`, `11525885`, and
`33218432`; pro-cymbal unions are `0`, `1`, `256`, and `257`. These are retained
as literal bitfields because different instrument families may use different
encodings. The overdrive/solo section begins at offsets 46,025 to 662,270.

This milestone proves structural readability and corpus-wide invariants. It
does not yet claim lane, instrument, difficulty, HOPO, or cymbal semantics;
those require correlation against matching standard MIDI evidence.