"""Convert a bounded version-15 HXMESH for the RB4PC test scene."""
import argparse
import math
import struct
from pathlib import Path


def convert(data, offset):
    if offset < 0 or offset + 61 > len(data):
        raise ValueError("Mesh offset outside the source")
    if data[offset:offset + 12] != b"HXMESH\r\n\x01\0\0\0":
        raise ValueError("Unsupported HXMESH magic or byte order")
    version, layout, vertex_count, triangle_count = struct.unpack_from("<4I", data, offset + 12)
    if version != 15 or layout not in (2, 6) or not (3 <= vertex_count <= 4096 and 1 <= triangle_count <= 8192):
        raise ValueError("Unsupported mesh layout or counts")

    vertices_begin = offset + 61
    stride = 80 if layout == 2 else 52
    triangles_begin = vertices_begin + vertex_count * stride
    end = triangles_begin + triangle_count * 12
    if end > len(data):
        raise ValueError("Truncated mesh payload")
    vertices = []
    for index in range(vertex_count):
        start = vertices_begin + index * stride
        if layout == 2:
            values = struct.unpack_from("<20f", data, start)
        else:
            position = struct.unpack_from("<3f", data, start)
            normal = tuple(max(-1.0, value / 32767) for value in struct.unpack_from("<3h", data, start + 12))
            uv = struct.unpack_from("<2e", data, start + 44)
        vertex = values[:3] + values[16:18] if layout == 2 else position + normal + uv
        if not all(math.isfinite(value) for value in vertex):
            raise ValueError("Nonfinite mesh position or UV")
        vertices.append(vertex)
    triangles = list(struct.iter_unpack("<3I", data[triangles_begin:end]))
    if any(len(set(face)) != 3 or max(face) >= vertex_count for face in triangles):
        raise ValueError("Invalid mesh triangle indices")
    signature = "RB4PC-STATIC-MESH-1" if layout == 2 else "RB4PC-STATIC-MESH-2"
    lines = [signature, f"{vertex_count} {triangle_count}"]
    lines.extend(" ".join(format(value, ".9g") for value in vertex) for vertex in vertices)
    lines.extend(" ".join(str(index) for index in face) for face in triangles)
    return "\n".join(lines) + "\n", end


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--offset", type=lambda value: int(value, 0), default=0)
    args = parser.parse_args()
    try:
        mesh, end = convert(args.source.read_bytes(), args.offset)
        with args.output.open("x", encoding="ascii", newline="\n") as output:
            output.write(mesh)
        print(f"HXMESH payload: [{args.offset}, {end})")
    except (OSError, ValueError, struct.error) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()