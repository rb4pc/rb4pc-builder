# Texture containers

Version 0.57.0 adds read-only inspection of Forge texture containers. The
research inputs remain outside this repository and must come from a user's own
legally obtained game data.

## Verified paired observation

One matched 512x512 texture extracted from PS4 and PC/RBVR archives was parsed
using the layout implemented by LibForge's public `TextureReader`:

| Field | PS4 | PC |
|---|---:|---:|
| outer magic | 6 | 6 |
| platform version | `0x0c` | `0x09` |
| opaque header bytes | 124 | 172 |
| mipmap entry bytes | 20 | 12 |
| marker after entries | 7 | 6 |
| mipmaps | 8 | 8 |
| footer bytes | 28 | 28 |

Every paired mipmap had the same dimensions, flags, byte length, and SHA-256.
The payloads were therefore byte-identical for this sample; only container
metadata differed. This is evidence that this texture can preserve compressed
payload data during a future container conversion. It is not yet evidence that
all textures use the same opaque header fields.

Files exported by ForgeTool with names ending in `.png_ps4` or `.png_pc` may be
ordinary PNG images beginning with `89 50 4e 47`. Such an export is not a Forge
texture container and is intentionally rejected by `rb4pc-texture-probe`.

## Reproduction

```text
rb4pc-texture-probe <ps4-container> <pc-reference-container>
```

The command parses both files, hashes every mipmap independently, and reports
whether dimensions, flags, lengths, and bytes match. It performs no writes and
does not claim that renaming or copying a PNG creates a valid PC container.

## Conversion boundary

LibForge's `TextureWriter` serializes an already-populated `Texture`; it does
not translate the PS4 opaque header to the PC header. RB4PC will not emit a
`.png_pc` until the PC header fields are understood across multiple paired
samples and the result can be verified by an independent reader/runtime.

## v0.58 corpus census

The recursive census was run against 3,017 user-supplied files carrying the
`.png_ps4` extension. The extension did not reliably identify the container:

| Signature | Parsed | Observation |
|---|---:|---|
| magic 6, version `0x0c` | 561 | PS4-style marker 7 |
| magic 6, version `0x09` | 304 | PC-style marker 6 despite `_ps4` suffix |
| magic 6, version `0x08` | 131 | older marker-6 variant |
| magic 4, version `0x08` | 837 | observed 164-byte opaque header |
| magic 3, version `0x07` | 1,033 | unsupported; not parsed |
| magic 3, version `0x08` | 151 | unsupported; not parsed |

The 1,833 accepted files form eleven structural families, including 256x256
payloads stored at both 4 and 8 bits per pixel and one 512x512 example in each
of two container families. The public LibForge source uses a 168-byte header
for magic 4; the real magic-4/version-8 corpus instead places the mipmap count
after 164 opaque bytes. RB4PC handles only that explicitly observed combination
and does not extrapolate the difference to other versions.

These results also establish that renaming based on `_ps4`/`_pc` is unreliable.
A future converter must inspect the binary signature and structural family.

## v0.59 magic-3 payloads

Magic-3 versions 7 and 8 place the mipmap count at offset `0x94`, followed by
12-byte `(width, height, flags)` entries and marker 5. The aggregate texture
storage begins immediately after the marker. Unlike magic 4 and 6, it has no
per-mipmap length prefixes.

Across the observed corpus, aggregate lengths correspond approximately to 4,
8, or 16 stored bits per pixel, with format- and dimension-dependent
alignment overhead. Because that overhead prevents proven per-level boundaries,
RB4PC reports these containers as an opaque aggregate payload. It records and
hashes the entire range from the post-marker offset through the 28-byte footer.
This makes all files censusable and comparable without pretending the GPU
tiling or swizzle layout has been decoded.

With this opaque representation enabled, the same 3,017-file corpus produces
18 structural families with 3,017 successful parses and zero rejected
signatures.

## v0.60 linear PS4-to-PC conversion

The first write path is intentionally restricted to the family for which the
PC container metadata is supported by a large corpus:

- source magic 6, version `0x0c`, marker 7;
- 256x256 base image with seven square mipmaps through 4x4;
- flag 1 on every level;
- a consistent linear storage rate of either 4 or 8 bits per pixel.

The canonical 172-byte PC header is constant across 201 observed 4bpp files and
89 observed 8bpp files. The 4bpp header also matches byte-for-byte the public
LibForge 256x256 header template after separating its embedded version field.
The 8bpp family differs at only four header byte positions and the generated
header hash matches all 89 observed examples.

Conversion changes the platform version to `0x09`, emits the canonical header,
drops the PS4-only eight bytes from each mipmap entry, changes marker 7 to 6,
and copies every length-prefixed mipmap and the 28-byte footer without altering
them. It creates a JSON manifest containing source, destination, and payload
SHA-256 values. The output is parsed again and compared to the source before
the operation succeeds.

Two real conversions, one 4bpp and one 8bpp, were accepted by both the RB4PC
parser and the independent LibForge `TextureReader`. This proves container
readability and payload preservation; it does not yet prove rendering by the
Rock Band VR engine. Magic-3, magic-4, version-8, 512x512, and other families
remain read-only.

## v0.61 artwork-aware song assembly

The builder can use the verified linear conversion while assembling a song
directory. `--assemble-song-with-art` accepts the three validated core song
files plus a supported `.png_ps4` source and writes the conventional layout:

```text
songs/<shortname>/notes.mid
songs/<shortname>/<shortname>.mogg
songs/<shortname>/<shortname>.mogg.dta
songs/<shortname>/<shortname>.png_pc
songs/<shortname>/<shortname>.png_pc.rb4pc-conversion.json
songs/<shortname>/session.json
```

Artwork assemblies use session schema version 2. The runtime requires the
canonical artwork filenames and verifies the SHA-256 of both the converted
texture and its conversion manifest. A missing, malformed, renamed, or modified
artwork artifact rejects the directory before it can be used by the runtime.

## v0.62 runtime artwork decoding

The runtime decodes the first mipmap of the supported PC texture family as BC1
for 4bpp payloads and BC3 for 8bpp payloads. Decoded pixels use the runtime's
32-bit framebuffer format and can be scaled into the song browser. Automated
fixtures cover both compression modes with a known opaque-red result.

## v0.158 batch conversion planning

The Builder GUI and CLI can recursively analyze `.png_ps4` and `.texture`
candidates without modifying them. The JSON plan records each relative path,
classification (`convertible`, `readOnly`, or `invalid`), exact reason, magic,
platform version, dimensions, mipmap count, and measured storage rate. Both the
single-file converter and batch planner use the same compatibility assessment.
This plan is the safety boundary for a later batch writer; it is not itself a
conversion operation.
## v0.162 transactional batch conversion

The CLI batch executor uses the shared conversion plan and processes only
`convertible` entries. It preserves relative directories, maps `_ps4` suffixes
to `_pc`, writes every per-texture hash manifest, and emits
`batch-summary.json`. A new destination is mandatory. Work occurs in a temporary
sibling directory that is recursively removed on failure and renamed to the
final destination only after every supported conversion succeeds.
## v0.166 independent batch verification

The batch verifier derives expected outputs from the source tree instead of
trusting `batch-summary.json`. It requires each converted texture and manifest,
parses source and destination containers, checks the canonical PC signature,
compares all mipmap payloads, recomputes source/destination/payload hashes, and
counts missing, invalid, and unexpected output files. Its JSON report is
complete only when every expected entry verifies and all three error counts are
zero.
## v0.170 Builder GUI batch workflow

The Builder GUI now exposes planning, transactional conversion, and independent
verification as separate Tools menu actions. Before conversion it displays the
convertible, read-only, and invalid counts plus the exact new destination. The
verification action requires the original source and converted batch folders and
writes its report to an explicit new JSON path. These GUI operations call the
same tested core used by the CLI.
## Catalog artwork from a mounted PC archive

A profile can place a `catalog_pc.hdr` and its companion ARK beside its
settings. The launcher mounts `pc/songs_download/catalog/catalog.panel`
once for the catalog session. This RB4PC descriptor contains
`RB4PC-CATALOG-1 <texture.png_pc> <size>`, where size is 32–128 pixels and
the referenced texture is a sibling record. The panel appears for songs
without package artwork and uses the runtime's existing text renderer.
The loader reports the internal record path for a missing texture.

Use `tools/validate-catalog-assets.ps1` with the built executables, a local
HDR and WAVE record, an original PS4-format texture fixture, and a test
song with Expert guitar notes between seconds 5 and 7. It builds and
repackages the archive, checks byte identity, renders the texture and
plays the normalized wave through the runtime, and drives selection
and return in the launcher before checking Quickplay, Practice and replay.
## Single-level 256×256 PS4 textures

The same bounded conversion supports a single individually stored 256×256
level with flag 1, version 12 and linear 4bpp or 8bpp payload length. It
preserves the stored level and footer and emits a single-level PC texture.
Synthetic BC1 and BC3 fixtures verify decoded pixels. The local PS4 UI
inventory yielded 35 additional 8bpp textures. All 35 passed the independent
payload verifier and rendered in RB4PC directly from a generated PC HDR/ARK.
Compatibility with the original game for this family remains unverified.
## Difficulty panel bounds experiment

The optional `difficulty.panel` record also accepts the RB4PC-specific
descriptor `RB4PC-DIFFICULTY-1 <texture.png_pc> <x> <y> <width> <height>`.
Coordinates are framebuffer pixels in the difficulty screen's artwork
region. The existing square catalog descriptor remains accepted.

`tools/test-difficulty-layout-fields.ps1` takes a local PS4 layout and a
tag offset logged by `tools/inspect-ps4-layouts.ps1`. It produces a control
and four binary copies, each with one altered little-endian float.
With the matching difficulty scene, it validates the modeled camera
origin against the scene and projects an RB4PC test panel. It packs
the panel and checks the bounds from the rendered framebuffer. The
RB4PC test supplies the panel and focal length. How the console loader
applies these fields remains unresolved.

Run `tools/validate-catalog-assets.ps1` with `-DifficultyCamera` against
the verified PS4 difficulty record revision to check the camera and normalized rectangle
variants alongside mipmap payload identity, PC archive rendering,
audio, Quickplay, Practice and replay. This mode extracts the matching
layout and scene directly from the supplied HDR/ARK using the inspector.
Each geometry block is tested with a control and four single-field changes.

### Scene instance projection fields

The PS4 executable's scene instance registration declares
`projection_offset` at object offset `0x88` with children `x` and `y`
at relative offsets 0 and 4. It declares `projection_rect` at
`0x90` with `width` and `height` at relative offsets 0 and 4.
In the examined PS4 executable, the scene instance constructor at
image address `0x4362e0` initializes the pair at `0x88` to zero
and the pair at `0x90` to two IEEE-754 values of `1.0`.
The registration also declares `draw_order` at `0x80` and
`masked_by_scenes` at `0x98`.

The native projection routine at image address `0x4365f0` reads all
four fields and returns the rectangle as
`(0.5 - width/2 + x*aspectCorrection, 0.5 - height/2 + y, width, height)`.
The correction is the ratio of the target aspect to the supplied
aspect. With matching aspects it is 1. The RB4PC rectangle probe uses
that matching-aspect case, so changing width or height preserves the
panel center when the offsets stay fixed.

The native copy routine at `0x437c90` preserves both projection
pairs when duplicating the scene instance. In the projection call
at `0x6b80ab`, the four outputs flow through `0x41a7e0` to
`0x3d8990`. That routine compares and stores the four floats
at offsets `0x1c` through `0x28` of the destination and calls
the associated update routine only when they change.

In extracted layout records, the draw-order candidate is at tag +4.
The projection candidate occupies tag +12 through tag +27. The
difficulty record contains four default floats there, while the
title overshell instance contains `(0, -0.19, 1, 1)`. The field order,
width, and default values support the candidate mapping. The file
reader-to-object assignment is still unverified. The separate
pre-tag group is used in the RB4PC camera experiment.

Use `tools/convert-difficulty-panel.ps1` with the layout, its scene
instance tag offset, and the name of a converted PC texture to write
a standalone `difficulty.panel`. The converter checks that the tag
resolves to the difficulty scene and that the resulting artwork fits
the launcher. Place the descriptor beside its texture before packing
the catalog HDR/ARK. The projection rectangle regression uses this
converter directly.

Two count-prefixed lists start immediately after the four projection
floats. The first contains 32-bit values consistent with instance IDs.
The second contains scene string indices. In seven instances in
`game.layout_ps4`, the second list contains index 39, which resolves
to `ui/btm/btm_cutscene.scene`. This matches the order and shape of
the native `masked_by_scenes` and `masked_by_dynamic_scenes` fields.

Supply `-TextureFamilySource` to the catalog regression to include
a prepared directory of single-level 256×256 PS4 textures. The script
converts and independently verifies the full batch, packs it into a
separate HDR/ARK and records every framebuffer checksum after mounting.

An isolated execution of the PS4 projection routine reproduced the
formula in 12 comparisons. Inputs were the extracted difficulty
rectangle, the title overshell rectangle, and the four single-field
difficulty copies. Each was tested at matching and differing aspects.
The harness populated the documented object fields explicitly. It
did not execute the original layout loader.

### Eight-level 512×512 PS4 textures

Conversion also accepts a linear 8bpp chain of eight square mipmaps,
from 512×512 down to 4×4, with flag 1 on every level. The independent
batch verifier checks each level's dimensions, flags and payload.
Use `rb4pc-runtime-probe <header.hdr> --render-texture <record> <level>`
to render an individual level from the archive. Omitting the level
keeps the full-resolution default.

The 716×716 single-level PS4 album frame also uses the linear 8bpp
family. Its 512656 bytes match the BC3 block count. An independent
DDS decode matched the PS4 and PC RGBA pixels, including transparent
pixels. The converted container was mounted by the launcher from
the PC catalog HDR/ARK.

The standalone texture input in the catalog regression can be
replaced with `-TextureRecord` to extract the PS4 artwork from
the supplied HDR/ARK. The difficulty camera mode also extracts
and converts the difficulty layout before packing. Both archive
builds convert their texture and wave inputs independently and
must match byte for byte. Missing catalog and difficulty textures
are tested separately and must report the respective archive path.

For the 512×512 family, supply `-TextureFamilyMipLevels 8` with
`-TextureFamilySource`. The joint regression renders all eight
levels of each archived texture and rejects an additional index.
The 12-texture local corpus produced 96 framebuffer checksums
matching an independent DDS decode of the source BC3 blocks.

The packed scene reader creates components through their registered
factory and dispatches virtual slot `0x68` at `0x106ccf`. For
`SceneInstance` this reaches `0x107300`, which calls the property
iterator at `0x108590`. The generic property reader at `0x112ca0`
recurses into the two projection structs. Their four scalar members
are registered with type 0, whose handler at `0x112f0d` reads and
copies a 32-bit value and advances the cursor by four bytes.

An isolated test of the native scalar instructions used the two
extracted Entity buffers, with the cursor initialized at each
projection tuple. It copied the four values bit-for-bit into object
offsets `0x88`, `0x8c`, `0x90` and `0x94`. This includes the
title overshell vertical offset of -0.19. The isolated test does not
reproduce the dispatcher's preceding cursor traversal.

A follow-up trace started eight bytes before the rectangle. Native
property registration places the 32-bit `draw_order` first,
followed by three one-byte fields: `unique_resource`,
`use_threaded_poll` and `reenter_shared_children`. The native
scalar reader aligns the cursor to four bytes before reading
`x`, so the one remaining byte between the flags and the rectangle
is padding. Replaying that sequence on the extracted difficulty
and title records reached the rectangle without resetting the cursor.
The difficulty background instance also verified the nonzero
`use_threaded_poll` case. The replay begins at `draw_order`;
it does not run the original game or deserialize the entire scene.
