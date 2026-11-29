# RBMID five-fret chord duration

Version 0.3480.0 resolves the only apparent geometry exception left by the first RBMID/MIDI correlation milestone.

## Evidence

The paired corpus contains 68 songs, 134 `PART GUITAR`/`PART BASS` tracks, and 270,323 ordered RBMID-gem/MIDI-chord pairs. The earlier audit compared RBMID length with the longest lane sustain in each MIDI chord. That produced 63 small differences (`-9`, `-8`, or `-6` ticks), all in `smellsliketeen` `PART GUITAR`.

For every one of those 63 chords, RBMID length equals the shortest component-lane sustain. Applying the shortest-lane rule across the complete corpus produces:

- 270,323/270,323 matching start ticks;
- 270,323/270,323 matching shortest-lane durations;
- 270,323/270,323 matching lane masks;
- 134/134 tracks with exact four-difficulty counts and complete geometry.

The 63 chords are therefore not malformed and are not `no-tail` exceptions. They are chords whose component MIDI notes have slightly different end ticks. The RBMID gem stores the shortest component duration.

## Boundary

This rule is verified for five-fret `PART GUITAR` and `PART BASS` gems in the local paired corpus. It is not automatically assigned to drums, keys, vocals, or unrelated RBMID arrays. The correlation remains read-only and native writing remains disabled pending the remaining field rules.