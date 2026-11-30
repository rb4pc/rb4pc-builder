# Verified song-package installation

Version 0.5360.0 turns the earlier read-only install plan into a conservative transaction:

```text
RB4PCBuilder.exe <source-package-directory> --plan-song-install <target-directory> <new-plan.json>
RB4PCBuilder.exe <source-package-directory> --install-song-packages <target-directory>
```

The source directory is scanned for `<shortname>_pc.hdr` plus its declared ARK. Installation eligibility requires a structurally ready package and exactly one of each pinned Forge custom core family: compiled MOGG DTA, MOGG, moggsong metadata, RBMID, RBSong, and songdata. Official/DLC-only compiled MIDI, Fusion, and licks families are not substituted into this custom-package rule.

## Transaction contract

The install plan now records SHA-256 for every source operation. Execution requires an existing target directory, at least one eligible package, unique destinations, and zero collisions. Existing files are never overwritten. HDR and ARK files are copied into `.rb4pc-song-install-part`, checked for exact size and hash, then renamed into the target. Any exception removes every file published by that transaction and the staging directory.

After publication, RB4PC rescans the target, requires each expected song to remain ready and core-complete, checks the final file sizes and hashes again, mounts each installed HDR/ARK set, validates its path-hash index, resolves every record to a bounded ARK location, and rejects incomplete remounts.

## Evidence

The real v0.5320.0 `abcdefu` package installed two files totaling 15,168,620 bytes. The installed HDR retained SHA-256 `a6040f6975f2c26e891c45a98b395f6e6c1ad902c4b8c526796dbf1d4cac15b6`; the ARK retained `6c008e62ed077f4d8e13e49d3ad6db5a9209168f11d5e39aa0fa6b3db150ab1c`. Post-install scanning reported one ready/core-complete song, all 15 records resolved, and all six Forge custom core families. Repeating the command was rejected at collision preflight, left no staging residue, and preserved both hashes.

This proves safe local installation and package remounting. It does not prove that Rock Band VR or another original target executable accepts the installed package. `nativeConversionComplete` therefore remains `false` pending independent target-consumer validation.
## Six-family package

Version 0.5760.0 applies the same collision refusal, staged publication, post-copy hash verification, rescan, and remount checks to the template-free six-family package. See [template-free song installation](template-free-song-installation.md).