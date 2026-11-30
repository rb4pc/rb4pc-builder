# Native RBVR RBMID writer

Version 0.5560.0 adds `--write-rbvr-native`, a deterministic RBVR-format `rbmid_pc` writer built on the complete RB4 writer.

```text
rb4pc-rbmid-probe notes.mid --write-rbvr-native output.rbmid_pc
```

## Primary-source rule

At pinned LibForge commit `31208f52f6460e64bdf42893ed2157f895b0baae`, ForgeTool `con2rbvr` reads the source RBMID, changes `Format` from RB4 `0x10` to RBVR `0x2f`, sets `VREvents` to an empty object, and serializes with `RBMidWriter`. That adds exactly:

- one zero `UnkVrTick` after `FinalEventTick` (4 bytes);
- seven empty VR-event array counts, one zero scalar, and one final empty-array count before the embedded MIDI resource (36 bytes).

RB4PC records both insertion boundaries while constructing the existing verified RB4 structure, changes the format word, and inserts those 40 zero bytes. It does not infer non-empty VR-only event semantics.

## Verification

The synthetic test writes both variants, requires RBVR size to equal RB4 size plus 40, strictly parses to exact EOF, observes eight VR-event array summaries with zero records, and verifies deterministic repeated output.

For the real `abcdefu` evidence MIDI:

- RB4PC output size: 312,505 bytes;
- SHA-256: `412f49fb6ab9be292ad8a78cd0a512dd0f8070e4c041a2a78cadb445069e689f`;
- a separately loaded local LibForge 0.1.19 reader/writer transformed the RB4 file using the pinned `con2rbvr` rule and produced the same size and SHA-256, byte for byte;
- ForgeTool `rbmid2mid` recovered the source MIDI with exact SHA-256 equality;
- the RB4PC parser reports format 47, complete file, ordered preview/vocal ranges, matching playable/gem-track counts, and no trailing bytes.

ForgeTool `test` reports only `Format: a=16, b=47`; the real Forge-generated RBVR reference reports the identical warning because that command deliberately reconverts to RB4 before comparison. It reports zero errors for both.

## Boundary

This proves the empty-VR-events conversion used by ForgeTool for this input family. It does not author non-empty VR events or a song-specific RBSong venue graph, and it is not yet selected by transactional assembly. `nativeConversionComplete` remains `false`.