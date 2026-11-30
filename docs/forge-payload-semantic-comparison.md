# Forge custom-package payload comparison

Version 0.5520.0 compares the logical payloads of a real package produced by ForgeTool 0.1.19 with the current RB4PC production package. The source installation is read only; extracted evidence stays under the untracked build directory.

## Reproduction boundary

`rb4pc-forge-inspector --extract-prefix` extracts every song record through the HDR-declared logical ARK size. The extractor now passes that declared size to protected-ARK detection. An ordinary ARK whose payload happens to contain a plausible key-material descriptor can no longer be misclassified as protected. Automated coverage creates such a descriptor collision, copies it byte exactly, extracts every generated production record, and compares every extracted SHA-256 with its assembly source.

The real Forge package contains seven records in this order: compiled MOGG DTA, moggsong DTA, RBMID, RBSong, songdata, artwork, and MOGG. The RB4PC package contains the same six required families plus two optional rhythm CSVs. All reference and generated records extract within the declared ARK boundary.

## Measured semantic differences

| Property | ForgeTool reference | RB4PC package | Interpretation |
| --- | --- | --- | --- |
| RBMID format word | `0x2f` (RBVR) | `0x10` (RB4) | Both parse completely and LibForge accepts both, but this is not target-game equivalence. |
| RBMID complete-file audit | complete | complete | Track names are unique, preview/vocal ranges are ordered, and playable/gem-track counts agree in both. |
| RBSong resource/entity versions | 14 / 20 | 17 / 30 | The generated package currently preserves a user-owned template rather than authoring a song-specific venue graph. |
| Songdata layout | 1,202-byte native record | 1,202-byte native record | Both parse with type 11, version -1, `ugc_plus`, and their own internally consistent identity/timing fields. |
| Rhythm CSV | absent | two preserved tables | These are optional observed resources, not a universal custom-package requirement. |

The generated RBSong/MIDI timing audit finds 1,162 venue keys, including 244 outside the source MIDI timeline. Installed corpus evidence proves that some valid editor/animation keys can lie outside the final MIDI event, so this measurement is a warning and not a rejection rule. It does show why accepting an unrelated template cannot be promoted to semantic conversion.

## Consequence

The next writer target is RBVR RBMID format `0x2f`, with byte-structured comparison against the Forge reference and independent ForgeTool/LibForge acceptance. RBSong remains losslessly transported until song-specific authoring rules are proven. `nativeConversionComplete` remains `false`; reader acceptance alone is not original-game proof.