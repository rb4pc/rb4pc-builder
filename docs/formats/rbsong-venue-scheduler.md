# Read-only RBSong venue scheduler

Version 0.2480.0 turns the verified `PropKeysSymCom` timing data into a deterministic, read-only event timeline. Each event preserves:

- the original floating-point quarter-note position;
- tempo-map-derived seconds, including negative pre-roll;
- target class and property;
- the literal symbol, including whitespace;
- native track and key indices for reproducible ordering.

```text
RB4PCBuilder.exe <input.rbsong> --build-rbsong-venue-timeline <input.mid> <report.json>
```

The JSON output is an inspection artifact. It does not execute camera, lighting, crowd, post-processing, or stage effects.

## Ordering contract

Events are sorted by their original quarter-note position. Sorting is stable, so events at the same position retain native track traversal and key order. The 68-song strict corpus produces 51,291 events, including four negative pre-roll events, with no decreasing timestamp. There are 14,880 events whose timestamp equals the immediately preceding event, exercising the simultaneous-event rule extensively.

## Scheduler contract

`VenueEventScheduler` owns an immutable timeline and a cursor:

- `reset()` returns to the beginning; the next advance includes negative pre-roll and zero-time events;
- `advance_to(seconds)` emits every pending event at or before the requested time exactly once;
- moving backwards through `advance_to` is rejected;
- `seek(seconds)` is the explicit discontinuity operation and positions the cursor after events at that instant;
- `pending_event_count()` reports events not yet emitted.

Seeking intentionally emits no historical events because RB4PC does not yet know which properties are stateful, momentary, interpolated, or require reconstruction. A later semantic layer must define that behavior per property before seeking can rebuild venue state.

## Validation

Automated fixtures verify tempo conversion, exact-once dispatch, explicit seeking, reset behavior, rejection of backwards advancement, and JSON preservation. Corpus validation covers all 68 strict RBSong/MIDI pairs and all 51,291 decoded keys.

## Boundary

This milestone schedules data but does not interpret it. No rendering effect, symbol normalization, interpolation policy, property-state model, or `rbsong` writer is included.