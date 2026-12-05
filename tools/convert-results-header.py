"""Convert the two observed PS4 results-header textures for the RB4PC launcher."""
import argparse
import struct
import tempfile
from pathlib import Path

from PIL import Image


TEXTURE_NAMES = ("header_background_ui.png", "gold_bar_top_ui.png")
RESOURCE_PREFIX = "ui/textures/screen_header/"
PIXEL_OFFSET = 164
TRAILER_SIZE = 28


def read_texture(source):
    data = source.read_bytes()
    if len(data) < PIXEL_OFFSET + TRAILER_SIZE:
        raise ValueError(f"Truncated texture: {source}")
    if struct.unpack_from("<4I", data) != (6, 12, 1, 1):
        raise ValueError(f"Unsupported texture header: {source}")

    width, height = struct.unpack_from("<2I", data, 136)
    encoding, length = struct.unpack_from("<2I", data, 156)
    if (encoding != 7 or width == 0 or height == 0
            or length != width * height * 4
            or len(data) != PIXEL_OFFSET + length + TRAILER_SIZE):
        raise ValueError(f"Unsupported RGBA payload: {source}")
    return Image.frombytes("RGBA", (width, height), data[PIXEL_OFFSET:PIXEL_OFFSET + length])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("entity", type=Path, help="Extracted results_header.entity_ps4")
    parser.add_argument("textures", type=Path, help="Directory with the two extracted .png_ps4 files")
    parser.add_argument("output", type=Path, help="New directory for the converted PNGs")
    args = parser.parse_args()

    try:
        entity = args.entity.read_bytes()
        missing = [
            RESOURCE_PREFIX + name for name in TEXTURE_NAMES
            if b"\0" + (RESOURCE_PREFIX + name).encode("ascii") + b"\0" not in entity
        ]
        if missing:
            raise ValueError(f"Missing entity references: {', '.join(missing)}")

        sources = [args.textures / (name + "_ps4") for name in TEXTURE_NAMES]
        absent = [str(source) for source in sources if not source.is_file()]
        if absent:
            raise ValueError(f"Missing PS4 header textures: {', '.join(absent)}")
        if args.output.exists():
            raise ValueError(f"Output already exists: {args.output}")

        args.output.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix=".results-header-", dir=args.output.parent) as folder:
            staged = Path(folder) / "pngs"
            staged.mkdir()
            for name, source in zip(TEXTURE_NAMES, sources):
                read_texture(source).save(staged / name, "PNG")
            staged.rename(args.output)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
