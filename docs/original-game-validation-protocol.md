# Original-game validation protocol

Version 0.5800.0 adds a bounded user-run protocol for the only remaining consumer boundary that cannot be tested without an installed original game. Version 0.5840.0 separates the already-proven package result from the still-external game result:

```powershell
.\tools\target-consumer-validation.ps1 -Mode Prepare `
  -BuilderPath <RB4PCBuilder.exe> -PackageDirectory <package> `
  -GameDirectory <user-owned-game-directory> -EvidenceDirectory <new-evidence-directory>

# Launch the user-owned game manually and observe whether the custom song is discovered and playable.

.\tools\target-consumer-validation.ps1 -Mode Collect `
  -BuilderPath <RB4PCBuilder.exe> -PackageDirectory <package> `
  -GameDirectory <user-owned-game-directory> -EvidenceDirectory <evidence-directory> `
  -Outcome Passed -Observation '<short non-copyrighted observation>'

# When hardware/runtime prevents reaching the game catalog, use Blocked with an explanation.
# -Outcome Blocked -Observation '<external blocker>'

.\tools\target-consumer-validation.ps1 -Mode Rollback `
  -BuilderPath <RB4PCBuilder.exe> -PackageDirectory <package> `
  -GameDirectory <user-owned-game-directory> -EvidenceDirectory <evidence-directory>
```

`Prepare` refuses collisions through the existing install plan, performs the verified transactional installation, then records only filenames, sizes, hashes, paths, and timestamps. Its receipt sets `packageValidated: true`, `gameValidated: false`, and `gameValidationStatus: not-tested`. `Collect` requires every installed byte to retain the receipt hash and stores only a short user observation. It maps `Passed` to `accepted`, `Failed` to `rejected`, and `Blocked` to `blocked`; a blocked outcome requires a non-empty explanation and cannot set `gameValidated` or `provesOriginalGameAcceptance`. It does not copy game assets, screenshots, logs, or copyrighted payloads. `Rollback` again verifies every hash and moves the installed HDR/ARK into an evidence-side `rollback` directory instead of deleting them, so recovery remains possible. It refuses a changed or missing file and prevents path escape from the selected game directory.

## Protocol verification

The full Prepare → Collect → Rollback sequence was exercised against an isolated directory with the real six-family `abcdefu` package. Preparation installed two files/14,840,160 bytes, the receipt retained the known HDR and ARK hashes, collection explicitly recorded an automated-fixture failure with `provesOriginalGameAcceptance=false`, and rollback left the game directory empty while preserving both files and hashes under `rollback`.

A local Rock Band VR installation was prepared and its generated package remained hash-identical, but the original executable could not reach a catalog verdict because Meta Horizon Link required compatible physical headset configuration. This is recorded as a blocked game-validation attempt, not as acceptance or rejection. A future user-run `Passed` report is evidence to review, not an automatic global completion switch. `nativeConversionComplete` remains `false` and no GitHub Release is published.
