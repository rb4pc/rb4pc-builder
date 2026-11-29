# RBMID semantic baseline

Version 0.3400.0 starts semantic investigation without changing the strict, read-only RBMID boundary. The new `--inspect-semantics` report derives relationships from fields already parsed by the complete structural reader; it does not rename unknown fields or claim gameplay behavior.

## Corpus evidence

The audit was run over all 98 distinct readable user-owned RBVR payloads. Every file satisfied these relations:

- the structural reader reached exact EOF;
- the checked track-name array contained one unique name per embedded MIDI track;
- `playableTrackCount` equalled the number of gem-track structures;
- the final timing tick was greater than the global final-event tick;
- the final timing tick covered the embedded-MIDI final-track tick;
- preview start was not later than preview end;
- files with vocal structures stored an ordered global low/high vocal range.

The final tick exceeded the global final-event tick by 1 to 316,317 ticks. This is reported as a measured delta, not assigned a gameplay meaning.

`measureCount - downbeatCount` ranged from -12 to 96; only 61 of 98 files had equality. The tool therefore exposes this delta but deliberately does not treat either count as an alias for the other.

## Interface

```text
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-semantics <report.json>
```

The JSON report uses schema version 1, scope `rbmid-semantic-baseline`, and evidence policy `derived-relations-only`. Input files are never modified.

## Boundary

This milestone establishes correlation infrastructure and confirmed corpus-wide relations. It does not yet correlate individual gems, notes, phrases, events, or difficulties against independently matching standard MIDI, and it does not enable native RBMID writing.