# RBMID and MIDI five-fret correlation

Version 0.3440.0 adds a strict, read-only correlation between native RBMID gem structures and independently extracted standard MIDI charts. The scope is deliberately limited to exact-name `PART GUITAR` and `PART BASS` tracks and the established easy, medium, hard, and expert five-fret note ranges.

## Corpus

The local paired corpus contains 68 songs and 134 eligible five-fret tracks. Every eligible RBMID track has one exact-name MIDI partner.

All 134 tracks have identical per-difficulty RBMID gem and MIDI chord counts. The audit then compared 270,323 ordered event pairs using:

- start tick;
- sustain length in ticks;
- five-lane bit mask.

Start ticks and lane masks match for all 270,323 pairs. The initial longest-lane duration comparison matched 270,260 pairs and isolated 63 small differences in `smellsliketeen` `PART GUITAR`. The v0.3480.0 follow-up proves that RBMID uses the shortest component-lane sustain; under that rule all 270,323 durations match.

With the verified shortest-lane duration rule, all 134 tracks have fully identical event geometry.

## Interface

```text
rb4pc-rbmid-probe <input.rbmid_pc> --correlate-midi <notes.mid> <report.json>
```

The JSON report uses schema version 1 and scope `rbmid-midi-five-fret-correlation`. It reports aggregate counts and mismatch categories without copying song event payloads into the report. Neither input is modified.

## Confirmed semantics

Within the paired corpus, RBMID gem-track order follows the corresponding named chart-track order for `PART GUITAR` and `PART BASS`; the four nested arrays correspond to easy, medium, hard, and expert; each RBMID gem corresponds in order to one same-tick, same-lane MIDI chord.

The observed RBMID length field equals the shortest component-lane sustain for every paired five-fret chord; the separate duration-rule document records how the apparent 63-event exception was resolved. HOPO, no-tail, pro-cymbal, drums, keys, and vocal semantics remain outside this milestone.