# RBMID vocal field retention

Version 0.3600.0 changes the strict native RBMID reader from summary-only vocal decoding to lossless in-memory retention of every field already bounded by the parser.

## Retained records

Each vocal track now retains both phrase arrays, every vocal note, percussion ticks, and freestyle regions. Phrase records preserve native time and tick pairs, two provisionally named integer fields, flags, all nine padding bytes, pitch bounds, the unknown byte, and the percussion flag. Note records preserve the provisionally named leading integer, both MIDI pitches, time and tick geometry, lyric text, and every flag or unknown byte.

Unverified integers remain named `unknown_index`, `unknown_index_a`, and `unknown_index_b`. The reader does not promote them to phrase-index semantics without separating evidence. Reports continue to expose only aggregate lyric counts and diversity, so user-owned lyric text is retained for future round-trip writing but is not copied into inspection JSON.

## Validation

The synthetic binary fixture verifies retained note geometry, text, flags, percussion ticks, and freestyle bounds. The strict reader also reaches exact EOF for all 98 distinct available payloads after the change. That corpus contains 286 vocal tracks, 98,182 vocal notes, 2,547 percussion ticks, and 6,711 freestyle regions.

## Boundary

This milestone establishes preservation, not MIDI equivalence or native writer validity. The next stage correlates the retained RBMID notes with the independently extracted `PART VOCALS`, `HARM1`, `HARM2`, and `HARM3` MIDI tracks and classifies the provisional fields before enabling vocal serialization.