"""Convert two observed PS4 PropAnim curves for RB4PC gameplay effects."""
import argparse
import math
import struct
from pathlib import Path


def propanim_blob(path, name):
    data = path.read_bytes()
    kind = b"PropAnimResource"
    marker = struct.pack("<I", len(kind)) + kind + struct.pack("<I", len(name)) + name
    if data.count(marker) != 1:
        raise ValueError(f"{path}: expected one inline {name.decode()} resource")
    start = data.index(marker) + len(marker)
    words = struct.unpack_from("<8I", data, start)
    if words[:4] != (18, 1, 0, 0) or words[5:] != (0x97B4E7C0, 360, 3):
        raise ValueError(f"{path}: unexpected PropAnim header")
    position = start + 32
    components = []
    for _ in range(words[7]):
        size = struct.unpack_from("<I", data, position)[0]
        position += 4
        components.append(data[position:position + size])
        position += size + 8
    size = struct.unpack_from("<I", data, position)[0]
    blob = data[position + 4:position + 4 + size]
    if (components != [b"EntityHeader", b"PropAnim", b"PropKeysFloatCom"]
            or len(blob) != size or b"TKey<ValueTangentFloat>" not in blob):
        raise ValueError(f"{path}: unsupported curve component")
    return blob


def keys(blob, expected_size, count_offset, expected_count):
    if len(blob) != expected_size or struct.unpack_from("<I", blob, count_offset)[0] != expected_count:
        raise ValueError("Unsupported key table")
    frames = []
    for i in range(expected_count):
        frame, value, incoming, outgoing, mode = struct.unpack_from("<ffffI", blob, count_offset + 4 + i * 20)
        if (mode != 1 or not all(math.isfinite(x) for x in (frame, value, incoming, outgoing))
                or frame < 0 or (frames and not frame > frames[-1][0])):
            raise ValueError("Invalid or unsupported curve key")
        frames.append((frame, value))
    return frames


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("smasher_entity", type=Path)
    parser.add_argument("energy_meter_entity", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        hit = keys(propanim_blob(args.smasher_entity, b"gem_hit_anim.propanim"), 776, 556, 7)
        energy = keys(propanim_blob(args.energy_meter_entity, b"inner_bar_fade.propanim"), 688, 544, 3)
        if not math.isclose(hit[-1][0], 10.5) or hit[-1][1] != 0 or energy != [(0., 1.), (6., 0.), (12., 1.)]:
            raise ValueError("Unexpected timing or endpoints")
        amplitude = max(abs(value) for _, value in hit)
        # RB4PC maps transform displacement to pulse intensity and inverts
        # the meter fade for its activation overlay. Playback uses 30 fps.
        with args.output.open("x", encoding="ascii", newline="\n") as output:
            output.write("RB4PC-GAMEPLAY-CURVES-1\n")
            for label, curve in (("hit", [(frame, abs(value) / amplitude) for frame, value in hit]),
                                 ("overdrive", [(frame, 1 - value) for frame, value in energy])):
                output.write(f"{label} {len(curve)}\n")
                for frame, value in curve:
                    output.write(f"{frame / 30:.9f} {value:.9f}\n")
    except (OSError, ValueError, struct.error) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()