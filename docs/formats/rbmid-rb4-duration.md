# RB4 five-fret duration rule

Version 0.3880.0 resolves the 69 five-fret duration differences isolated by the ForgeTool RB4 oracle. The rule is format-specific and must not replace the already verified RBVR rule.

## Verified serialization rules

For an authored guitar or bass chord:

- RBVR stores the shortest duration among the component lanes.
- ForgeTool RB4 stores the duration of the highest-numbered playable lane, equivalent to the highest MIDI note in the five-lane difficulty range.
- If the source contains a duplicate playable note with the same start tick and lane, ForgeTool RB4 stores zero duration for that combined gem.

The highest-lane rule explains 61 differences in `smellsliketeen` `PART GUITAR`. The duplicate-lane rule explains four events in `tutorial_04_fullsong` `PART BASS` and four in `tutorial_solo` `PART BASS`.

## Corpus result

Across 68 independently generated ForgeTool RB4 files, all 134 paired guitar/bass tracks and all 270,323 events now match in count, start tick, duration, and lane mask. The previous shortest-lane comparison remains available as a diagnostic and reports exactly the 69 format differences; the format-aware comparison reports zero. Eight duplicate-lane events are counted explicitly.

Drums retain their existing simultaneous-group comparison because separate per-lane RBMID records are order-sensitive. This milestone resolves five-fret geometry for the RB4 writer oracle; remaining work still includes deterministic serialization of flags, sections, vocals, globals, maps, markup, embedded MIDI, and timing data before a complete native writer can be enabled.