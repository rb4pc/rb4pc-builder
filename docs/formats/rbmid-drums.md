# RBMID drum correlation

Version 0.3560.0 extends paired RBMID/MIDI correlation to `PART DRUMS` across 68 songs.

## Gem representation

Drum gems are not grouped into chords. Each MIDI note in the difficulty-relative ranges 60–64, 72–76, 84–88, and 96–100 becomes one RBMID gem. Simultaneous kick/pad notes remain separate records.

All 68 tracks have exact four-difficulty counts, covering 286,787 gem/note pairs. Their ticks form 194,499 simultaneous groups. Every group has an identical multiset of lane masks and durations in RBMID and MIDI. Version 0.4240.0 resolves the former ordered difference: ForgeTool sorts equal-start drum gems by end tick and then source order. All 286,787 ordered records now match.

## Final 32-bit field

ForgeTool's RB4 output stores `0` or `1`, unlike the RBVR `0x100`/`0x101` values. The bit is set for yellow/blue/green cymbals and clear for kick, red, and toms. MIDI notes 110/111/112 define half-open tom intervals. Hard and expert apply a three-tick anticipation at marker starts; this explains the four formerly exceptional `beastandtheharlot` events and yields zero mismatches across 286,787 gems.

## Parser evidence

The standard MIDI reader now preserves note-on source order independently of note-off pairing. This proves that the remaining ordered differences are not caused by losing MIDI source order.

## Boundary

Version 0.4240.0 verifies and writes the complete ordered RB4 drum-gem block, including exact float starts and 16-bit millisecond durations. The 68-file native prefix is byte-identical through `overdriveSoloOffset`; later RBMID sections remain separate work.