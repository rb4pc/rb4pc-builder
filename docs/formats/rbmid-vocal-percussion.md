# RBMID vocal percussion correlation

Version 0.3680.0 correlates the native vocal percussion-tick arrays with paired standard MIDI across 68 songs.

## Exact rule

For every mapped vocal track, the native percussion array is the multiset of start ticks of MIDI note 96. Across 190 tracks, the corpus contains 2,291 native ticks and 2,291 note-96 events. Every tick matches exactly, including multiplicity. All percussion entries occur on `PART VOCALS`; the harmony arrays are empty.

MIDI note 97 is distinct. The paired corpus contains 685 note-97 events, and none occurs in a native percussion-tick array. A writer must therefore serialize note 96 only and must not merge notes 96 and 97.

## Independent checks

The correlation report exposes native counts, MIDI 96/97 counts, and separate multiset intersections. A synthetic fixture verifies one note-96 tick and the absence of a note-97 match. The full corpus has exact note-96 count and tick equality in 190/190 paired vocal tracks.

## Freeform-region boundary

The same investigation confirmed that the following native two-float arrays use millisecond-scale ordered intervals. Their boundaries align with spaces around authored vocal phrases, and `HARM3` shares the `HARM2` array in every one of the 39 paired four-part cases. However, the phrase-edge margin is not yet explained by one verified rule across the corpus. The exploratory candidates were removed rather than becoming writer behavior.

Native vocal serialization remains disabled until freeform regions, remaining note flags, and any observed phrase records have deterministic rules or an explicit preservation source.