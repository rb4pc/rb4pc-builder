# RBMID vocal last-note rule

Version 0.3760.0 resolves the retained RBVR `last_note` flag against standard-MIDI vocal phrases across 68 paired songs, 190 vocal tracks, and 55,148 authored notes. Version 0.3840.0 additionally separates the canonical ForgeTool RB4 behavior.

## Phrase source

`PART VOCALS` and `HARM1` use their own MIDI phrase markers (notes 105 and 106). `HARM2` and `HARM3` use the `HARM1` phrase markers. Phrase membership is half-open: a vocal note belongs when its start tick is at or after the phrase start and before the phrase end.

For each phrase, the candidate is the authored note with the greatest start tick; equal starts choose the longer note. Two continuation cases suppress a phrase-end flag:

- a later phrase marker starts before the current phrase marker ends, so the overlapping phrases form one continuing region;
- the candidate ends within the phrase and the next authored note is a `+` destination portamento beginning less than `PPQ / 4` ticks (one sixteenth note) after that end.

Otherwise the candidate receives `last_note`. Generated portamento bridge records are not authored-note candidates. ForgeTool RB4 uses the direct candidate for every phrase and does not apply the two RBVR continuation suppressions.

## Corpus result

The RBVR rule predicts exactly all 6,256 stored flags: 2,500 in `PART VOCALS`, 1,925 in `HARM1`, 1,143 in `HARM2`, and 688 in `HARM3`. There are zero false positives and zero false negatives across all 190 paired tracks.

This resolves generation of `last_note`; it does not enable native RBMID writing by itself. Lyric shift, the literal byte values 1/2/3, freestyle edge rules, phrase-record fields, and other unverified sections still require deterministic evidence or preservation before a native writer can be enabled.