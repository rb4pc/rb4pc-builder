# RBMID vocal MIDI correlation

Version 0.3640.0 correlates the losslessly retained native vocal-note arrays with independently extracted standard MIDI across 68 paired songs.

## Track mapping

Native vocal arrays map by index to `PART VOCALS`, `HARM1`, `HARM2`, and `HARM3`. The corpus contains 199 native array positions: 190 have a corresponding MIDI track and all nine unpaired positions are empty. No non-empty native vocal track is left without paired evidence.

## Authored notes

Standard MIDI notes in the vocal pitch range 36–84 map to native notes by the exact tuple `(start tick, duration ticks, MIDI pitch)`. All 55,148 MIDI notes have an identical native tuple. Ordered comparison is not used because native portamento records are interleaved with authored notes.

## Generated portamento records

The remaining 10,525 native records are generated portamento bridges. Every record:

- has an empty lyric and the portamento flag;
- begins at the end tick and pitch of the preceding authored MIDI note;
- ends at the start tick and pitch of the following authored MIDI note; and
- corresponds to a continuation lyric token whose text starts with `+`.

`HARM2` and `HARM3` use their own lyric event at a tick when present; otherwise they inherit the continuation token from `HARM1`. With that precedence, the rule predicts exactly 10,525 records with zero false positives and zero false negatives. Continuation variants such as tokens with suffix modifiers are intentionally recognized by the `+` prefix rather than only by exact string equality.

## Validation boundary

The correlation proves tick, duration, pitch endpoints, portamento insertion, track order, and empty-track handling for the paired corpus. Native phrase arrays are absent in this corpus, while note flags beyond the portamento rule still require separate semantic classification. This remains a read-only milestone; native serialization is not enabled yet.