# RBMID drum correlation

Version 0.3560.0 extends paired RBMID/MIDI correlation to `PART DRUMS` across 68 songs.

## Gem representation

Drum gems are not grouped into chords. Each MIDI note in the difficulty-relative ranges 60–64, 72–76, 84–88, and 96–100 becomes one RBMID gem. Simultaneous kick/pad notes remain separate records.

All 68 tracks have exact four-difficulty counts, covering 286,787 gem/note pairs. Their ticks form 194,499 simultaneous groups. Every group has an identical multiset of lane masks and durations in RBMID and MIDI. A small ordered comparison difference is solely the internal permutation of simultaneous pads; group content has zero mismatches.

## Literal 0x100/0x101 field

The final 32-bit gem word previously labelled provisionally as `pro_cymbal` contains only `0x100` and `0x101` in the paired drum corpus. The low bit is set for yellow/blue/green cymbals; MIDI notes 110, 111, and 112 mark intervals where those colors are toms, so the low bit is cleared there. Kick and red also use `0x100`.

This rule matches 286,783 of 286,787 events. The four exceptions occur in `beastandtheharlot` exactly at a tom-marker end tick. A half-open marker interval `[start, end)` is correct everywhere else; making the end inclusive creates 336 mismatches. The writer must retain the four-event boundary evidence rather than silently generalizing it.

## Parser evidence

The standard MIDI reader now preserves note-on source order independently of note-off pairing. This proves that the remaining ordered differences are not caused by losing MIDI source order.

## Boundary

The milestone verifies drum gem counts and grouped geometry completely, and the tom/cymbal low bit with four explicit boundary exceptions. Drum fills, Big Rock Endings, mix events, and animation arrays remain separate sections. Native RBMID writing remains disabled until required sections and boundary policies are resolved.