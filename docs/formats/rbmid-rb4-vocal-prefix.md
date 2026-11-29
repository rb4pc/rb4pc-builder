# Native RB4 VocalTracks-prefix writer

Version 0.4320.0 extends deterministic native RB4 serialization through the complete `VocalTracks` block and ends exactly at `globalFieldsOffset`.

## ForgeTool-compatible construction

The writer reproduces the locally installed ForgeTool 0.1.19 behavior rather than approximating vocal data from the visible note list. It implements:

- canonical track order for `PART VOCALS`, `HARM1`, `HARM2`, and `HARM3`, omitting tracks without playable vocal notes;
- fake and authored phrase generation from MIDI notes 105/106, including combined phrase flags, 640-tick leading padding, harmony phrase inheritance, phrase-note indices, pitch ranges, pitched/unpitched state, and percussion-section state;
- authored notes 36–84, cleaned lyric text, exact Forge/MidiCS float timing, phrase indices and flags, `#`, `^`, `%`, `$`, and `+` semantics;
- generated `+` portamento bridge notes and direct ForgeTool RB4 last-note behavior;
- note-96 percussion ticks while note 97 marks a percussion phrase without entering the tick array;
- gap-derived freestyle regions with the exact 600/800 ms thresholds and 50/100 ms margins;
- `HARM1` lyric inheritance for `HARM2`/`HARM3`, `HARM3` phrase/freestyle behavior, and the final region ending at the next Forge measure boundary.

The MIDI parser now retains time-signature changes and reproduces ForgeTool's hard-coded 480-tick measure grid. This includes final-tick time-signature changes that defeat a simple `ceil(finalTick / measureLength)` calculation.

## Verification

The writer was compared with 68 independently generated ForgeTool RB4 files:

- 68/68 prefixes are byte-identical through `globalFieldsOffset`;
- 190 vocal tracks, 14,898 phrase records, 65,673 vocal notes, 2,291 percussion ticks, and 4,580 freestyle regions match;
- 16,667,468 cumulative prefix bytes match exactly;
- the corpus includes zero-, one-, three-, and four-track vocal arrangements plus multiple time-signature changes;
- deterministic unit fixtures cover phrase/note/percussion/freestyle serialization and the final-tick signature boundary;
- repeated generation is deterministic and output remains non-overwriting.

```text
rb4pc-rbmid-probe <input.mid> --write-rb4-vocal-prefix <output.bin>
```

The output remains an explicitly partial prefix, not a complete `rbmid_pc`. Global fields and all later structures must still be serialized and independently validated before complete-file or ForgeTool-readability claims are made.