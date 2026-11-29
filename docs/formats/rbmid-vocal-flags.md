# RBMID vocal-note flag correlation

Version 0.3720.0 correlates retained native vocal-note flags with lyric metaevents in 68 paired songs and 190 vocal tracks.

## Lyric source precedence

Both MIDI text type 1 and lyric type 5 can carry authored vocal tokens. When both occur at the same tick, type 5 takes precedence. `HARM2` and `HARM3` use their own token at a tick when present and otherwise inherit the `HARM1` token. This resolves a source token for all 55,148 authored notes.

## Verified rules

- A continuation token whose text starts with `+` sets the portamento flag on the authored destination note. It also generates the bridge record documented by the vocal geometry milestone. All 10,525 destination flags match.
- `#` or `^` predicts unpitched. The rule matches 1,730 of 1,731 stored flags; one `beastandtheharlot` `HARM1` note is an explicit false negative with no marker.
- `^` predicts generous-unpitched. All 221 stored flags match.
- No range-divider flag is set in the paired corpus. The `%` candidate also predicts none, so this is absence evidence rather than a proven positive rule.

## Preserved unknowns

The authored-note unknown byte uses literal values 1, 2, and 3. Harmony tracks use 1; values 2 and 3 occur on `PART VOCALS`. No meaning is assigned, and a writer must preserve or derive the field only after independent evidence separates its semantics.

The corpus has 280 lyric-shift flags, 6,256 last-note flags, and 1,663 hidden-lyric flags. Lyric shift is disjoint from `$`; none of the tested special-character candidates reproduces it. The last-note rule is resolved separately in [RBMID vocal last-note rule](rbmid-vocal-last-note.md), and `$` is proven to control hidden lyrics in [RBMID vocal hidden-lyric rule](rbmid-vocal-hidden-lyrics.md). Lyric shift remains retained and read-only for RBVR; the independently generated ForgeTool RB4 corpus uses false for every note.

Native vocal writing remains disabled until unresolved flags and freeform/phrase sections have deterministic rules or an explicit preservation source.