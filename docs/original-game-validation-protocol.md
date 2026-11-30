# Original-game validation protocol

Version 0.5800.0 adds a bounded user-run protocol for the only remaining consumer boundary that cannot be tested without an installed original game:

```powershell
.\tools\target-consumer-validation.ps1 -Mode Prepare `
  -BuilderPath <RB4PCBuilder.exe> -PackageDirectory <package> `
  -GameDirectory <user-owned-game-directory> -EvidenceDirectory <new-evidence-directory>

# Launch the user-owned game manually and observe whether the custom song is discovered and playable.

.\tools\target-consumer-validation.ps1 -Mode Collect `
  -BuilderPath <RB4PCBuilder.exe> -PackageDirectory <package> `
  -GameDirectory <user-owned-game-directory> -EvidenceDirectory <evidence-directory> `
  -Outcome Passed -Observation '<short non-copyrighted observation>'

.\tools\target-consumer-validation.ps1 -Mode Rollback `
  -BuilderPath <RB4PCBuilder.exe> -PackageDirectory <package> `
  -GameDirectory <user-owned-game-directory> -EvidenceDirectory <evidence-directory>
```

`Prepare` refuses collisions through the existing install plan, performs the verified transactional installation, then records only filenames, sizes, hashes, paths, and timestamps. `Collect` requires every installed byte to retain the receipt hash and stores only a short user observation; it does not copy game assets, screenshots, logs, or copyrighted payloads. `Rollback` again verifies every hash and moves the installed HDR/ARK into an evidence-side `rollback` directory instead of deleting them, so recovery remains possible. It refuses a changed or missing file and prevents path escape from the selected game directory.

## Protocol verification

The full Prepare → Collect → Rollback sequence was exercised against an isolated directory with the real six-family `abcdefu` package. Preparation installed two files/14,840,160 bytes, the receipt retained the known HDR and ARK hashes, collection explicitly recorded an automated-fixture failure with `provesOriginalGameAcceptance=false`, and rollback left the game directory empty while preserving both files and hashes under `rollback`.

No Steam or Oculus Rock Band VR installation is present on the current machine, so no original executable was launched and no acceptance claim is made. A future user-run `Passed` report is evidence to review, not an automatic global completion switch. `nativeConversionComplete` remains `false` and no GitHub Release is published.