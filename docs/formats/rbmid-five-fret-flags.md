# RBMID five-fret HOPO and no-tail flags

Version 0.3520.0 correlates the remaining five-fret gem flags against 68 paired standard MIDI files. The audit covers 134 `PART GUITAR`/`PART BASS` tracks and 270,323 ordered events.

## HOPO rule

The stored RBMID HOPO flag is reproduced for all 270,323 events by this evidence-backed rule:

1. the current gem has exactly one lane;
2. its lane mask is disjoint from the previous gem mask, including when the previous gem is a chord;
3. the start-to-start tick distance is strictly less than the stored track HOPO threshold;
4. the difficulty-relative `base + 5` MIDI marker forces HOPO;
5. the difficulty-relative `base + 6` MIDI marker forces strum and has precedence.

The corpus contains 18,505 stored HOPO events and zero rule mismatches. Marker intervals use a half-open `[start, end)` boundary. The four five-fret bases remain 60, 72, 84, and 96 for easy through expert.

## No-tail evidence

The corpus contains 248,327 `no-tail` events and 21,996 tailed events. No-tail durations range from 18 to 150 ticks; tailed durations range from 174 to 22,668 ticks.

Two candidate rules both reproduce all 270,323 flags:

- duration is strictly less than the stored HOPO threshold;
- duration is strictly less than 160 ticks.

The local corpus has no duration in the separating interval, so it cannot distinguish which rule is causal. A writer must retain this ambiguity explicitly and use paired native evidence before treating either candidate as universally proven.

## Boundary

These results apply to five-fret guitar and bass gems. Drums, keys, vocals, pro-cymbal flags, and other RBMID sections require separate correlation. The workflow remains read-only and does not yet enable native writing.