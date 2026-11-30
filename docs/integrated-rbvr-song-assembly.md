# Integrated RBVR song assembly

Version 0.5600.0 selects the verified RBVR `rbmid_pc` writer in every new transactional native-song assembly. This closes the format mismatch identified in v0.5520.0 without changing the separate explicit RB4 writer/oracle.

## Contract

- New non-audio schemas are 35–42; verified-audio schemas are 49–50.
- Every new native manifest binds `"rbmidFormat": 47` next to the RBMID filename and SHA-256.
- Runtime resolution requires the schema family, format claim, parsed format `0x2f`, exact file-size boundary, and zero trailing bytes to agree.
- Older schemas 0–34 remain readable under their existing RB4 `0x10` contract.
- An absent or changed format claim is rejected before the directory becomes playable.
- No-vocal MIDI uses zero RBVR vocal ranges. The RB4-only `low=100/high=0` sentinel is removed instead of weakening the strict RBVR parser.

Publication remains transactional. A failed writer, format check, resource conversion, or later validation leaves neither a destination nor a staging directory.

## Reproducible evidence

The real local `abcdefu` verified-audio assembly emitted schema 49 and a 312,505-byte RBVR file with SHA-256 `412f49fb6ab9be292ad8a78cd0a512dd0f8070e4c041a2a78cadb445069e689f`. That is the same byte-identical output established by the v0.5560.0 independent LibForge writer oracle. The whole-song verifier decoded 7,799,738 frames in 1,905 blocks and completed 657/657 autoplay hits.

The production profile contains eight records and 15,104,153 payload bytes. The generated HDR SHA-256 is `734490b1146b3971240cba652fd59bd3b47971f220a1236de8a1279d5eff1a9a`; its ARK SHA-256 is `a0e7521b1dccabd7d75cfb006ad6223676e847decdf18c521d71f691d31fd240`. Full re-extraction reproduced all eight source hashes. ForgeTool listed the same eight records, and the pinned LibForge gate accepted all six required families, including RBMID format 47, with `independentReaderComplete=true`.

Automated coverage also proves deterministic RBVR writing, strict exact-EOF parsing, no-vocal normalization, production source-to-ARK equality, full extracted-payload equality, format-claim tamper rejection, archive tamper rejection, installation collision safety, and rollback.

## Boundary

This is independent ForgeTool/LibForge acceptance, not original Rock Band VR or Rock Band 4 engine acceptance. The RBSong and optional rhythm CSVs are still user-supplied, hash-bound resources; RB4PC does not yet author a song-specific venue graph or rhythm tables. Therefore `nativeConversionComplete` remains `false`.