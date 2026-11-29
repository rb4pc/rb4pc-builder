# RBMID and MIDI five-fret correlation

Version 0.3440.0 adds a strict, read-only correlation between native RBMID gem structures and independently extracted standard MIDI charts. The scope is deliberately limited to exact-name `PART GUITAR` and `PART BASS` tracks and the established easy, medium, hard, and expert five-fret note ranges.

## Corpus

The local paired corpus contains 68 songs and 134 eligible five-fret tracks. Every eligible RBMID track has one exact-name MIDI partner.

All 134 tracks have identical per-difficulty RBMID gem and MIDI chord counts. The audit then compared 270,323 ordered event pairs using:

- start tick;
- sustain length in ticks;
- five-lane bit mask.

Start ticks and lane masks match for all 270,323 pairs. Duration also matches for 270,260 pairs. The only 63 duration differences occur in `smellsliketeen` `PART GUITAR`; its four per-difficulty counts, every start tick, and every lane mask still match. The report preserves this exception rather than treating duration identity as universal.

Of 134 tracks, 133 therefore have fully identical event geometry. Count identity is corpus-wide; duration identity is not.

## Interface

```text
rb4pc-rbmid-probe <input.rbmid_pc> --correlate-midi <notes.mid> <report.json>
```

The JSON report uses schema version 1 and scope `rbmid-midi-five-fret-correlation`. It reports aggregate counts and mismatch categories without copying song event payloads into the report. Neither input is modified.

## Confirmed semantics

Within the paired corpus, RBMID gem-track order follows the corresponding named chart-track order for `PART GUITAR` and `PART BASS`; the four nested arrays correspond to easy, medium, hard, and expert; each RBMID gem corresponds in order to one same-tick, same-lane MIDI chord.

The observed RBMID length field usually equals MIDI chord duration, but the 63-event exception prevents promoting that relationship to an unconditional rule. HOPO, no-tail, pro-cymbal, drums, keys, and vocal semantics remain outside this milestone.