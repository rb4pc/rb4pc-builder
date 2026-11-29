# RBMID vocal hidden-lyric rule

Version 0.3800.0 resolves the retained native `show_lyric` flag against standard-MIDI lyric tokens across 68 paired songs, 190 vocal tracks, and 55,148 authored notes.

## Verified rule

Lyric metaevent type 5 takes precedence over text metaevent type 1 at the same tick. Each harmony uses its own token, with the existing `HARM1` fallback when needed. A source token containing `$` sets `show_lyric` to false; a token without `$` sets it to true. The native lyric string is normalized and does not retain the marker, so generation must use the source MIDI token rather than search the stored native lyric.

The rule predicts exactly all 1,663 hidden lyrics: 442 in `HARM2` and 1,221 in `HARM3`. `PART VOCALS` and `HARM1` contain none. Across the complete paired corpus there are zero false positives and zero false negatives.

This also disproves the earlier `$` candidate for `lyric_shift`: the 280 stored lyric-shift flags are disjoint from the 1,663 `$` tokens. Lyric shift remains unresolved for RBVR and must be preserved there rather than inferred. The ForgeTool RB4 oracle instead writes the canonical value false for every note.

Resolving `show_lyric` does not enable native RBMID writing by itself. RBVR lyric shift, the literal byte values 1/2/3, freestyle edge rules, phrase-record fields, and other unverified sections still require deterministic evidence or preservation.