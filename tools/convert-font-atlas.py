"""Convert the observed PS4 FontImporter atlas and glyph metrics for RB4PC."""
import argparse
import math
import struct
import tempfile
import zlib
from pathlib import Path


def png_chunk(kind, payload):
    return (struct.pack(">I", len(payload)) + kind + payload
            + struct.pack(">I", zlib.crc32(kind + payload)))


def make_atlas_png(width, height, alpha):
    rows = []
    for y in range(height):
        row = bytearray([0])
        for opacity in alpha[y * width:(y + 1) * width]:
            row.extend((255, opacity))
        rows.append(row)
    header = struct.pack(">IIBBBBB", width, height, 8, 4, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", header)
            + png_chunk(b"IDAT", zlib.compress(b"".join(rows), 9))
            + png_chunk(b"IEND", b""))


def convert_font(source, output):
    data = source.read_bytes()
    if (len(data) < 168 or struct.unpack_from("<2I", data) != (18, 1)
            or data[56:72] != b"\x0c\0\0\0FontImporter"):
        raise ValueError("unsupported PS4 FontImporter header")

    entity_end = 84 + struct.unpack_from("<I", data, 80)[0]
    pairs_at = entity_end + 69
    if pairs_at + 4 > len(data):
        raise ValueError("truncated font spacing table")
    pair_count = struct.unpack_from("<I", data, pairs_at)[0]
    metrics_at = pairs_at + 4 + 8 * pair_count
    if metrics_at + 12 > len(data):
        raise ValueError("truncated font metrics")
    enabled, version, count = struct.unpack_from("<3I", data, metrics_at)
    if (enabled, version) != (1, 6) or not 1 <= count <= 4096:
        raise ValueError("unsupported font metrics")

    glyphs_at = metrics_at + 12
    atlas_header = glyphs_at + 32 * count
    pixels_at = atlas_header + 156
    if pixels_at > len(data):
        raise ValueError("truncated font atlas header")
    mipmaps, width, height, flags = struct.unpack_from("<4I", data, atlas_header + 124)
    marker, size = struct.unpack_from("<2I", data, atlas_header + 148)
    if (mipmaps, flags, marker) != (1, 1, 7) or not 1 <= width <= 4096 or not 1 <= height <= 4096:
        raise ValueError("unsupported font atlas dimensions or storage")
    if size != width * height or pixels_at + size + 16 != len(data):
        raise ValueError("invalid font atlas payload length")

    glyphs = {}
    for at in range(glyphs_at, atlas_header, 32):
        code, glyph_width, bearing, advance, u, v, du, dv = struct.unpack_from("<Iiii4f", data, at)
        if not all(math.isfinite(value) and 0 <= value <= 1 for value in (u, v, du, dv)):
            raise ValueError("invalid glyph coordinates")
        x, y, right, bottom = (round(u * width), round(v * height),
                               round((u + du) * width), round((v + dv) * height))
        if (code in glyphs or code > 0x10ffff or 0xd800 <= code <= 0xdfff
                or right > width or bottom > height or right - x != glyph_width
                or not -4096 <= bearing <= 4096 or not 0 <= advance <= 4096):
            raise ValueError("invalid or repeated glyph")
        glyphs[code] = (x, y, glyph_width, bottom - y, bearing, advance)
    if ord("?") not in glyphs:
        raise ValueError("font has no question-mark replacement glyph")

    metrics = [f"RB4PC-FONT-1 {width} {height} {count}"]
    metrics += [" ".join(map(str, (code, *values))) for code, values in sorted(glyphs.items())]
    png = make_atlas_png(width, height, data[pixels_at:pixels_at + size])
    if output.exists():
        raise FileExistsError(output)
    with tempfile.TemporaryDirectory(dir=output.parent) as temporary:
        staged = Path(temporary) / "font"
        staged.mkdir()
        (staged / "atlas.png").write_bytes(png)
        (staged / "glyphs.txt").write_text("\n".join(metrics) + "\n", encoding="ascii", newline="\n")
        staged.rename(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    convert_font(args.source, args.output)


if __name__ == "__main__":
    main()
