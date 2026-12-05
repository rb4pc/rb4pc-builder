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

## Quickplay observation: abcdefu

In the local Rock Band VR session, abcdefu appeared in the Quickplay catalog, could be selected, and opened the gameplay highway. Status: **recognized in Quickplay; playback validation pending**. Gameplay did not start in the observed session. Rock Band VR also displayed `error_zero_players` after selecting Alive, so the observation does not establish whether the abcdefu audio, notes, or synchronization work in the original game.

## Second-song Builder validation

Só Os Loucos Sabem by Charlie Brown Jr. was assembled from a local custom chart, song.ini, and three stems. The local test inputs used shortname so_os_loucos_sabem and song_id 817340201. The test copy of song.ini omitted the textual vocal_gender value because the native writer expects a numeric value. FFmpeg encoded six channels of Vorbis, and the test MOGG wrapper used a v10 header without a seek table.

The Builder decoded all 10,261,896 frames at 48 kHz (213.79 seconds), verified exact seeking in its decoder, and reported zero clipped stereo samples. The local verifier completed 841/841 guitar autoplay hits. Production HDR/ARK assembly verified the contents of all six required records against their source hashes. The independent LibForge gate accepted the six-family package, and a verified installation into an isolated directory was rescanned as ready with coreComplete=true.

This result covers the Builder and independent tool readers.

## Quickplay observation: Só Os Loucos Sabem

On 2026-12-04, Rock Band VR listed Só Os Loucos Sabem by Charlie Brown Jr.
in Quickplay Classic Mode and loaded its audio and guitar notes in a
song session started from that list. The test added the six song records under
`pc/songs` to the base archive index using a separate ARK volume.
`LoadCustomSongs` was disabled, and the Oculus purchase and license
checks were left in place.

The 1:1 desktop mirror showed all five lanes and the hit line. The
player reported no perceptible audio, note, or strum timing offset.
The RBMID matched the source MIDI on start ticks, durations, and lanes
for all 2,465 guitar events across the four difficulties. The RB4PC
verifier hit 841/841 chords on Expert using the audio clock.

Status: **listed, playable in the observed Classic Mode session, and
legible in 1:1**. End-to-end latency in milliseconds and full-song
completion in RBVR remain unmeasured.
