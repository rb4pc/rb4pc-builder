# RBSong investigation closure audit

Version 0.2720.0 consolidates the RBSong investigation into a machine-readable boundary report:

```text
RB4PCBuilder.exe <input.rbsong> --audit-rbsong-investigation <report.json>
```

The audit does not use “complete” to mean that every original game behavior is known. It makes two separate claims:

- `currentLocalEvidenceExhausted: true`: every distinct question exposed by the currently available strict corpus has been decoded, measured, implemented read-only, classified as malformed, or assigned an explicit evidence dependency;
- `fullySemanticallyResolved: false`: renderer effects, the under-sampled `manual_cams` property, unobserved format variants, and native writing cannot be established from the local files alone.

Ten investigation areas carry explicit statuses and state the exact evidence that could reopen them. Six areas are resolved for observed/read-only use, three require new external evidence or samples, and the native writer remains blocked. The report embeds both the structural census for its input and the six-blocker writer-readiness audit.

This closes the current local investigation without inventing meanings or enabling a lossy writer. Future RBSong work is evidence-triggered: a new clean version family, property descriptor, nested resource, matching consumer trace, or independent writer round-trip can update the relevant area while preserving the rest of the conclusions.