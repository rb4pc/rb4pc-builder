# RBSong venue timing

Version 0.2440.0 correlates decoded `PropKeysSymCom` frames with a standard MIDI tempo map. The verified mapping is:

```text
midi_tick = stored_frame * MIDI_PPQ_division
```

A stored frame is therefore a musical quarter-note position, not a video frame, second count, or already-rounded MIDI tick. It may lie between integer MIDI ticks. RB4PC retains the original float, reports the nearest tick and residual for evidence, and converts the original position to seconds by integrating the MIDI tempo map.

```text
RB4PCBuilder.exe <input.rbsong> --correlate-rbsong-midi <input.mid> <report.json>
```

The command requires standard MIDI because installed `rbmid_pc` payloads are a separate container. For the validation corpus, RB4PC's protected-ARK decoder extracted each user-owned `rbmid_pc`; ForgeTool 0.1.19 produced the standard MIDI evidence input. ForgeTool is not embedded or required by the RB4PC parser itself.

## Corpus evidence

All 68 strictly valid installed song pairs use PPQ division 480. Their 1,349 venue tracks contain 51,291 keys:

| Measurement | Keys | Corpus share |
| --- | ---: | ---: |
| Within 0.01 tick of an integer MIDI tick | 24,004 | 46.80% |
| Also coincident with any MIDI event | 19,989 | 38.97% |
| Also coincident with a MIDI text event | 8,894 | 17.34% |
| Before MIDI tick zero (pre-roll) | 4 | 0.01% |
| Beyond the last MIDI event | 1,216 | 2.37% |

The 0.01-tick test accounts for float storage error; it is not required for a valid quarter-note position. Continuous authoring curves—especially camera, lighting, and post-processing tracks—commonly lie between ticks. Discrete tracks provide stronger cross-format evidence: for example, 205 of 259 `world_event` keys coincide with MIDI events, 194 at text-event ticks; all 259 remain within the MIDI timeline. Intensity, spotlight, singing, fog, pattern, and lighting tracks show the same mapping at different grid-match rates.

Four keys use negative pre-roll positions, while 1,216 editor/animation keys extend past the MIDI file's final event. They remain in the same quarter-note coordinate system and are reported separately rather than clamped or discarded. Negative positions convert to negative seconds using the initial tempo.

## Tempo conversion

`midi_quarter_note_to_seconds` walks the ordered MIDI tempo changes and integrates each PPQ interval. This preserves fractional positions rather than prematurely rounding them to a tick. The timing JSON reports the MIDI end, tested mapping, global match counts, and per-track first/last ticks, seconds, residual, and out-of-range counts.

## Boundary

This milestone verifies the time coordinate and tempo conversion. It does not yet implement venue rendering, normalize symbols, infer camera interpolation behavior, or write `rbsong` data.
