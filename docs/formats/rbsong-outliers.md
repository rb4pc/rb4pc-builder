# RBSong malformed outliers

Version 0.2560.0 adds strict diagnostic reports without weakening the parser:

```text
RB4PCBuilder.exe <input.rbsong> --diagnose-native-rbsong <report.json>
```

The report records file/header versions, strict validity, failure category/message, failure offset, declared value, and bytes remaining after the offending field.

## Corpus conclusion

The eight failing names represent only three unique payloads:

| Names | Resource/entity | Failure | Evidence |
| --- | --- | --- | --- |
| Six tutorial names | 16 / 30 | impossible component count | All six files are byte-identical, 21,335 bytes, SHA-256 `f676b4efd5c5d662f93c2afb68dd30000ae82d60874e17d4b09f52b765b443e9`; offset 2,134 stores `4294967295` components |
| `panama` | 17 / 30 | truncated string | Offset 28,414 declares 851,971 bytes, but only 61,982 remain after the length field |
| `tutorial_maps2` | 16 / 30 | truncated string | Offset 3,006 declares 4,325,378 bytes, but only 19,525 remain after the length field |

The six identical tutorial payloads are shared defective/placeholder data rather than six independent structural variants. LibForge reaches the same impossible count and raises arithmetic overflow. LibForge permissively returns truncated strings for the other two, but the native declared sizes exceed the physical files, so RB4PC retains its bounds failure.

## Policy

These files are classified as malformed corpus outliers, not supported variants. RB4PC does not reinterpret `0xffffffff` as an empty component list, synthesize missing string bytes, clamp lengths, or silently accept partial trees. Their headers remain inspectable and the diagnostic output is reproducible.

This resolves the outlier question for the available corpus. Investigation continues with version-gated fields, unknown values, inline-resource coverage, and writer prerequisites.