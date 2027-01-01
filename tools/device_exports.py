"""Collect only the four generated EGL fixtures and verify their modeling units."""
import base64
import hashlib
import json
import math
from pathlib import Path
import struct
import sys


# Expected world bounds in metres. Only these fixtures use one unrotated mesh,
# float32 positions and packed uint32 indices. Khronos checks general validity.
TEMPLATES = (
    ("Hero Cube", 12, (-.5, 0, -.5), (.5, 1, .5)),
    ("Sci-Fi Crate", 348, (-.49085343, .00914657, -.49085343), (.49085343, .99085343, .49085343)),
    ("Sculpt Head", 320, (-.9392361, .43125, -.46875), (.9392361, 1.36875, .46875)),
    ("Terrain Patch", 200, (-1.8, -.31815389, -1.8), (1.8, .31092799, 1.8)),
)
PREFIX = "INSTRUMENTATION_RESULT: thumbmesh_glb_"


def collect(lines, log):
    fields = {}
    for line in lines:
        if line.startswith(PREFIX):
            key, _, value = line[len(PREFIX):].rstrip().partition("=")
            if key in fields or key not in {str(i) for i in range(len(TEMPLATES))}:
                raise ValueError(f"Duplicate or unknown template number {key}")
            fields[key] = value
        else:
            log.write(line)
            sys.stdout.write(line)
    if len(fields) != len(TEMPLATES):
        raise ValueError("Expected four fresh template exports from this instrumentation run")
    return [base64.b64decode(fields[str(i)], validate=True) for i in range(len(TEMPLATES))]


def check(data, fixture, version):
    name, triangles, low, high = fixture
    magic, fmt, length, size, kind = struct.unpack_from("<4sIII4s", data)
    if (magic, fmt, length, kind) != (b"glTF", 2, len(data), b"JSON"):
        raise ValueError(f"{name}: invalid GLB header")
    doc = json.loads(data[20:20 + size])
    if doc["asset"]["version"] != "2.0" or doc["asset"]["generator"] != f"ThumbMesh Studio {version}":
        raise ValueError(f"{name}: expected glTF 2.0 and app {version}, got {doc['asset']}")
    binary = memoryview(data)[28 + size:]
    if struct.unpack_from("<I4s", data, 20 + size) != (len(binary), b"BIN\0"):
        raise ValueError(f"{name}: invalid BIN chunk")
    node, = doc["nodes"]
    if (doc["scenes"][doc["scene"]]["nodes"] != [0] or node["name"] != name
            or "matrix" in node or node.get("rotation", [0, 0, 0, 1]) != [0, 0, 0, 1]
            or node.get("scale", [1, 1, 1]) != [1, 1, 1]):
        raise ValueError(f"{name}: unexpected scene or transform")
    primitive, = doc["meshes"][node["mesh"]]["primitives"]
    if primitive.get("mode", 4) != 4 or doc["materials"][primitive["material"]]["name"] != "Studio Clay":
        raise ValueError(f"{name}: unexpected primitive or material")

    def read(index, layout, component, shape):
        accessor = doc["accessors"][index]
        view = doc["bufferViews"][accessor["bufferView"]]
        stride = struct.calcsize(layout)
        if (accessor["componentType"] != component or accessor["type"] != shape
                or view.get("byteStride", stride) != stride or "sparse" in accessor):
            raise ValueError(f"{name}: fixture layout changed")
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        return list(struct.iter_unpack(layout, binary[start:start + stride * accessor["count"]]))

    positions = read(primitive["attributes"]["POSITION"], "<3f", 5126, "VEC3")
    indices = read(primitive["indices"], "<I", 5125, "SCALAR")
    if len(indices) != 3 * triangles:
        raise ValueError(f"{name}: expected {triangles} triangles")
    # Measure the rendered vertices from the binary payload, independent of declared min/max.
    offset = node.get("translation", [0, 0, 0])
    for axis in range(3):
        values = [positions[i][axis] + offset[axis] for i, in indices]
        if (not all(map(math.isfinite, values)) or abs(min(values) - low[axis]) > 1e-5
                or abs(max(values) - high[axis]) > 1e-5):
            raise ValueError(f"{name}: incorrect world bounds on axis {axis}")


def main(out, receipt, reference=None):
    with (out / "tests.txt").open("w") as log:
        exports = collect(sys.stdin, log)
    version = json.loads(receipt.read_text())["versionName"]
    for index, data in enumerate(exports):
        path = out / f"template{index}.glb"
        path.write_bytes(data)
        check(data, TEMPLATES[index], version)
        if reference and (reference / path.name).read_bytes() != data:
            raise ValueError(f"{path}: optimized and debug output differ")
        print(f"{path}: {TEMPLATES[index][0]}, {TEMPLATES[index][1]} triangles, "
              f"bounds OK, SHA-256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main(*map(Path, sys.argv[1:]))
