# RBSong structural census

Version 0.2600.0 adds a recursive structural census:

```text
RB4PCBuilder.exe <input.rbsong> --census-native-rbsong <report.json>
```

It counts resource/header shapes, layer shapes, object revisions, component revision/unknown/property-count combinations, property types, inline types, and nesting depth.

## Complete strict corpus

The 68 valid records contain 136 resources: one outer `RBSongResource` tree and one inline `PropAnimResource:venue_authoring_data` each. Maximum inline depth is 1; no nested inline resource was observed.

Outer resources form four families: resource/entity versions 14/20 (2 records), 15/23 (1), 16/30 (2), and 17/30 (63). Every resource has one layer and every file-slot index is zero. Object revisions are limited to 0 (255 sentinel records), 2 (64 older objects), and 4 (1,441 newer objects). Every decoded component has revision 3.

## Stable component shapes

Observed component unknown values are not arbitrary:

- `Editor`: unknown 2 in the 64 older objects; unknown 5 in 1,441 newer objects;
- `EntityHeader`: unknown 0 or 1 with 17–19 properties;
- `PropAnim`: unknown 0 with four or five properties;
- `PropKeysSymCom`: unknown 0 with three properties in 56 older tracks, or unknown 1 with five properties in 1,293 newer tracks;
- `RBSongMetadata`: unknown 4 in all 68 records;
- `RBVenueAuthoring`: unknown 0 in all records;
- `RBCharLipSync`: unknown 1 in all 20 observed components.

Header fields gated by resource versions 15 and 16 are real shape data. Version-15 values distinguish outer and inline layer counts; version-16 values likewise vary with the resource tree. They must be preserved rather than normalized as padding.

## Boundary

The census proves read-side shape coverage for the available corpus. It does not establish the semantic names of unknown numeric fields or make the current in-memory tree lossless enough for a native writer. Writer readiness is audited separately.