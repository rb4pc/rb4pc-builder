# RBSong venue tracks

Version 0.2400.0 adds a read-only venue-track summary derived from the independently decoded `PropAnimResource:venue_authoring_data` tree.

## Verified mapping

A `PropKeysSymCom` component contains:

- `keys`: `array<struct{frame:float,value:symbol}>`;
- `interpolation`: observed as `0`;
- `driven_prop`: identifies the target class and property;
- optional editor-only visibility and color fields in newer records.

Across all 68 strictly valid installed records, every decoded track targets class `RBVenueAuthoring`, every key array is ordered by a non-decreasing stored `frame`, and every driven-property record uses the observed mode `0` and reference field `1`. The word `frame` is retained from the native schema; RB4PC does not yet claim a conversion from this number to seconds, beats, or MIDI ticks.

```text
RB4PCBuilder.exe <input.rbsong> --inspect-rbsong-venue <report.json>
```

The report contains track/property/key totals and one summary per track: target class/property, key count, first and last stored frame, monotonicity, and the exact distinct symbols. Whitespace and spelling are preserved because the corpus includes meaningful-looking variants such as `crowd_normal` and `crowd_normal `.

## Corpus evidence

The 68-record strict corpus contains 1,349 tracks, 25 target properties, and no non-monotonic track. The observed distribution is:

| Target property | Tracks | Total keys | Keys per track | Distinct symbols |
| --- | ---: | ---: | ---: | ---: |
| `bass_intensity` | 68 | 505 | 2–25 | 6 |
| `spot_vocal` | 68 | 478 | 1–59 | 2 |
| `spot_guitar` | 68 | 461 | 1–61 | 2 |
| `spot_drums` | 68 | 275 | 1–49 | 3 |
| `spot_bass` | 68 | 282 | 1–49 | 2 |
| `shot_bg` | 68 | 7,469 | 57–306 | 88 |
| `postproc` | 68 | 6,080 | 0–563 | 30 |
| `mic_intensity` | 68 | 1,026 | 4–67 | 13 |
| `world_event` | 68 | 259 | 1–12 | 4 |
| `lightpreset_keyframe` | 68 | 13,604 | 0–761 | 3 |
| `lightpreset` | 68 | 6,301 | 16–610 | 24 |
| `guitar_intensity` | 68 | 552 | 2–24 | 7 |
| `drum_intensity` | 68 | 788 | 4–71 | 7 |
| `crowd` | 68 | 385 | 1–10 | 8 |
| `stagekit_fog` | 66 | 1,197 | 1–45 | 2 |
| `shot_5` | 47 | 3,740 | 1–303 | 47 |
| `shot_bk` | 47 | 3,536 | 1–300 | 38 |
| `shot_gk` | 47 | 3,546 | 1–307 | 39 |
| `keyboard_intensity` | 47 | 103 | 0–10 | 5 |
| `spot_keyboard` | 47 | 59 | 1–11 | 2 |
| `part2_sing` | 25 | 87 | 1–37 | 2 |
| `part3_sing` | 25 | 93 | 1–31 | 2 |
| `part4_sing` | 25 | 67 | 1–31 | 2 |
| `pattern_keys` | 20 | 298 | 2–30 | 88 |
| `manual_cams` | 1 | 100 | 100 | 61 |

Stable small vocabularies include `on`/`off` for spot and fog tracks, `singalong_on`/`singalong_off` for part singing, `first`/`next`/`prev` for light-preset keyframes, and `verse`/`chorus`/`bonusfx`/`none` for world events. These are observed symbols, not yet runtime behavior contracts.

## Boundary

This milestone classifies and summarizes stored venue authoring data. It does not render venue events, convert frames to playback time, normalize symbols, or write new `rbsong`/`PropAnimResource` records.