# Native audio compatibility boundary

Version 0.5080.0 adds a full, non-mutating audit for a MOGG and its matching mix metadata:

```text
RB4PCBuilder.exe <source.mogg> --audit-native-audio <source.mogg.dta> <report.json>
```

The report is staged under `.rb4pc-part` and published by rename. It binds SHA-256 for both inputs, verifies MOGG version 10 and the embedded Ogg boundary, parses the Vorbis identification data, decodes the complete stream in bounded blocks, rejects stalls and non-finite PCM, applies the declared stem/pan/volume mix, accounts for clipping, requires transport completion, and verifies a midpoint seek. `nativeAudioReady` is true only when the decoded frame count exactly equals the final Ogg granule and every check passes. Inputs and compressed audio are never rewritten.

## Measured compatible family

Two distinct local production MOGGs pass the complete Builder audit:

| SHA-256 | Bytes | Ogg offset | Channels/rate | Decoded frames | Duration | Stems | Result |
| --- | ---: | ---: | --- | ---: | ---: | ---: | --- |
| `7528e1b89ea38eb01283e8c36f3d4a45fd2b5ce12aad77e610656bda9ef8d465` | 14,515,799 | 3,140 | 10 / 44,100 Hz | 7,799,738 | 176.865 s | 5 | ready |
| `173045048955435303bd3988d608d6281434daeaeacea4e42aea556c75debab9` | 15,164,634 | 3,020 | 10 / 44,100 Hz | 7,497,000 | 170.000 s | 5 | ready |

Together they decode 15,296,738 frames with finite PCM, exact internal granule agreement, exact midpoint seeks, finite stereo output, and completed transport. Their pre-clamp peaks are 1.25755 and 1.13502; the current safety clamp reports 94 and 37 clipped stereo samples respectively. These measurements remain visible for a future loudness policy.

## Independent decoder evidence

The embedded Ogg streams were also decoded from beginning to end by the independent NVorbis 0.10.5 implementation. It accepted both as 10-channel, 44,100-Hz Vorbis and produced only finite samples. NVorbis returned 7,799,738 frames for the first stream and 7,496,896 for the second—104 fewer than its final granule and the Builder decoder. This difference is recorded rather than normalized away. It does not prevent independent decoding, but it means cross-decoder terminal-trim equivalence is not proven for the second sample.

## Excluded families and remaining boundary

The installed protected `angel3.mogg` starts with the unsupported word `0x1473cd2a`; the audit rejects it before creating a report or staging residue. A deliberately truncated fixture is also rejected. No decryption, header substitution, or guessed conversion is attempted.

For the measured unencrypted v10/embedded-Ogg family, preserving the MOGG bytes is the native PC path; transcoding would be unnecessary and lossy. This conclusion does not generalize to protected/opaque MOGGs or other versions. The next integration step is to bind a successful audit into native-song assembly and its manifest while retaining `nativeConversionComplete: false` until the complete song and installation pass independent consumer validation.
## Transactional song integration (v0.5120.0)

The `--assemble-verified-native-song-with-resources` commands run the complete audit against the staged MOGG/mix pair before publication. Schemas 17/18 bind the audit report, its SHA-256, both source hashes, decoded frame count, and ready state. Runtime resolution rehashes the report and independently reparses the MOGG, Vorbis boundary, final granule, channel mix, and report claims.

A real schema-17 transaction published 13 files and 15,166,255 bytes only after decoding 7,799,738 frames. The separate whole-song verifier completed 1,905 audio blocks, 657/657 autoplay hits, finite stereo output, transport, and gameplay. Flipping one report byte caused hash rejection; changing only the manifest frame claim caused structural rejection; restoration returned to a passing whole-song verification. The manifest still reports `nativeConversionComplete: false` because remaining assets, final installation, and broader independent game-consumer evidence are unresolved.