# ForgeTool RB4 writer oracle

Version 0.3840.0 establishes an independently generated RB4 corpus as the target oracle for native `rbmid_pc` writing. The local ForgeTool 0.1.19 executable was invoked on user-owned standard MIDI files; neither ForgeTool nor generated song payloads are distributed by this repository.

## Reproducibility result

`mid2rbmid` generated 68/68 RB4 files totaling 35,217,006 bytes. The strict RB4PC reader reaches exact EOF with zero trailing bytes for every file. A `walkthisway` control produced the same 510,901-byte file through both `mid2rbmid` and `reprocess`, including an identical SHA-256 digest, showing that ForgeTool deterministically rebuilds RB4 from the embedded/source MIDI rather than preserving RBVR-only derived fields.

The corpus contains 202 paired instrument tracks and 190 paired vocal tracks with 55,148 authored vocal notes. Every instrument difficulty count matches. Start ticks and lane masks match throughout; 199/202 instrument tracks also have exact duration geometry. The 69 initially isolated duration differences are all `no_tail` events: 61 in `smellsliketeen` `PART GUITAR`, four in `tutorial_04_fullsong` `PART BASS`, and four in `tutorial_solo` `PART BASS`. Version 0.3880.0 resolves them with the format-specific highest-lane/duplicate-lane rule.

## Format-specific evidence

- ForgeTool RB4 writes `lyric_shift = false` for every authored vocal note. The paired RBVR inputs contain 280 true flags, so this is an intentional RB4 canonical default rather than a MIDI-derived rule.
- `$` still reproduces all 1,663 hidden-lyric flags with zero mismatches.
- RB4 uses the direct last-authored-note-per-phrase rule. RBVR additionally suppresses 16 intermediate ends caused by overlapping phrases or short cross-boundary portamento continuity. The format-aware correlator now reproduces both corpora with zero `last_note` mismatches.
- Nine no-vocal ForgeTool files contain the exact global vocal-range sentinel `(0 ms, tick 0, low 100, high 0)`. The strict reader accepts this tuple only for RB4 files with zero vocal notes and reports it separately; other inverted ranges remain rejected.

This oracle proves independent readability and gives the project a concrete byte-producing reference. Version 0.3920.0 writes the first 615,982 verified bytes across the corpus as exact lyric-section prefixes. Complete RB4PC native writing remains disabled until every remaining section is serialized and validated against ForgeTool.