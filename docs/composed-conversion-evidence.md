# Composed native-song conversion evidence

Version 0.5880.0 adds `tools/compose-conversion-evidence.ps1` to join four independently produced evidence sources without copying proprietary payloads:

1. the installed custom-song catalog;
2. the user-supplied LibForge/ForgeTool reader report;
3. the target-installation receipt; and
4. the target-consumer result.

The composer requires every catalog song to be ready and core-complete, pins the six-family Forge custom contract, requires accepted and bounded independent-reader checks, compares record counts, and requires the receipt and consumer result to contain identical filenames, sizes, and SHA-256 values. The installed HDR hash must also equal the header hash read independently by LibForge. Any mismatch aborts before publication and removes the temporary report.

The output separates `packageValidated`, `independentReaderValidated`, and `installationHashesValidated` from `gameValidated`. A blocked game attempt can produce a valid composed report but cannot set `completionReviewReady` or `nativeConversionComplete`. Even an accepted game result only makes the evidence ready for explicit completion review; this tool does not silently change the project-wide completion claim.

## Real evidence

The local `abcdefu` report composes one ready song, six records, and all six required families. It binds the known 486-byte HDR and 14,839,674-byte ARK hashes to the independent-reader and target evidence. The package, independent reader, and installation hashes are validated; Meta Horizon Link's physical-headset requirement leaves `gameValidationStatus: blocked`, `gameValidated: false`, `completionReviewReady: false`, and `nativeConversionComplete: false`.

Automated coverage verifies the blocked success path and changes one ARK hash in the target result. The changed evidence is rejected without either a final report or `.rb4pc-part` residue. No GitHub Release is produced.
## Live physical-file verification (v0.5920.0)

Version 0.5920.0 no longer relies on the receipt/result agreement alone. The composer resolves the receipt's source package and game directories, confines every filename to the selected directory, rereads every physical file, and compares its current size and SHA-256 with the evidence before creating the report. The report exposes `sourcePackageFilesValidated` and `installedFilesValidatedLive` separately and records both remeasured file sets.

The real source and installed `abcdefu` HDR/ARK pairs still match exactly. Automated coverage changes a byte in the live installed ARK after valid reports have been produced; composition rejects it before temporary-file creation and leaves no output residue. This strengthens package evidence but does not change the blocked original-game result or `nativeConversionComplete: false`.
## Deterministic current-builder reconstruction (v0.5960.0)

Version 0.5960.0 adds a mandatory independently rebuilt package directory to evidence composition. The current release Builder rebuilds the production HDR/ARK from the retained transactional song directory; the composer then confines and rehashes the rebuilt files against the same receipt map used for source and installation. `deterministicRebuildValidated` can only be true when all three physical copies have identical filenames, sizes, and SHA-256 values.

A clean current-builder reconstruction of `abcdefu` again produced the 486-byte HDR and 14,839,674-byte ARK with the exact established hashes. Automated coverage mutates the rebuilt HDR and confirms transactional rejection without output residue. This proves deterministic package regeneration with current code; it does not replace the still-blocked original-game validation.
## Independent reader on the rebuilt package (v0.6000.0)

Version 0.6000.0 requires a second LibForge/ForgeTool-assembly report generated directly from the rebuilt package. The composer validates its six-family contract, bounded entries, record count, accepted family checks, HDR hash, and exact reader-assembly hash set against the installed-package report. `rebuiltIndependentReaderValidated` is therefore direct consumer evidence rather than an inference from deterministic bytes alone.

LibForge accepted all 6/6 families in the current rebuilt `abcdefu` package, including RBVR-format-47 RBMID and version-14 RBSong. Automated coverage supplies an incomplete rebuilt-reader report and confirms rejection without output residue. Original-game validation remains independently blocked by headset configuration.