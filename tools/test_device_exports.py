import io
import json
import struct
import unittest
from contextlib import redirect_stdout

from device_exports import PREFIX, check, collect


def cube_corner(position=.5, translation=.5, version="2.1.0"):
    # A single triangle spans the known bounds of the fixture. The declared
    # POSITION bounds deliberately stay constant for the changed-payload test.
    binary = struct.pack("<9f3I", -.5, -.5, -.5, position, .5, .5, .5, -.5, .5, 0, 1, 2)
    doc = {
        "asset": {"version": "2.0", "generator": f"ThumbMesh Studio {version}"},
        "nodes": [{"mesh": 0, "name": "Corner", "translation": [0, translation, 0]}],
        "scene": 0, "scenes": [{"nodes": [0]}],
        "materials": [{"name": "Studio Clay"}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "indices": 1, "material": 0}]}],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "type": "VEC3", "count": 3,
             "min": [-.5] * 3, "max": [.5] * 3},
            {"bufferView": 1, "componentType": 5125, "type": "SCALAR", "count": 3}
        ],
        "buffers": [{"byteLength": len(binary)}],
        "bufferViews": [{"buffer": 0, "byteLength": 36}, {"buffer": 0, "byteLength": 12, "byteOffset": 36}]
    }
    text = json.dumps(doc).encode()
    text += b" " * (-len(text) % 4)
    return (struct.pack("<4sIII4s", b"glTF", 2, 28 + len(text) + len(binary), len(text), b"JSON")
            + text + struct.pack("<I4s", len(binary), b"BIN\0") + binary)


class ExportTests(unittest.TestCase):
    fixture = ("Corner", 1, (-.5, 0, -.5), (.5, 1, .5))

    def test_world_bounds_and_label(self):
        check(cube_corner(), self.fixture, "2.1.0")
        with self.assertRaisesRegex(ValueError, "generator"):
            check(cube_corner(version="2.0"), self.fixture, "2.1.0")
        for data in [cube_corner(translation=.501), cube_corner(position=.501),
                     cube_corner(position=float("nan"))]:
            with self.assertRaisesRegex(ValueError, "world bounds"):
                check(data, self.fixture, "2.1.0")
        with self.assertRaisesRegex(ValueError, "header"):
            check(cube_corner()[:-4], self.fixture, "2.1.0")

    def test_triangle_count_and_material(self):
        name, _, low, high = self.fixture
        with self.assertRaisesRegex(ValueError, "triangles"):
            check(cube_corner(), (name, 2, low, high), "2.1.0")
        with self.assertRaisesRegex(ValueError, "material"):
            check(cube_corner().replace(b"Studio Clay", b"Studio Sand"), self.fixture, "2.1.0")

    def test_unordered_capture_and_log(self):
        lines = [f"{PREFIX}{i}=YQ==\n" for i in (2, 1, 3, 0)]
        log = io.StringIO()
        with redirect_stdout(io.StringIO()):
            self.assertEqual([b"a"] * 4, collect(["OK\n", *lines, "end\n"], log))
        self.assertEqual("OK\nend\n", log.getvalue())

    def test_missing_duplicate_invalid_or_extra(self):
        lines = [f"{PREFIX}{i}=YQ==\n" for i in range(4)]
        for invalid in [lines[1:], lines + lines[:1], lines + [PREFIX + "4=YQ=="],
                        lines[:3] + [PREFIX + "3=%%%"]]:
            with self.assertRaises(ValueError):
                collect(invalid, io.StringIO())


if __name__ == "__main__":
    unittest.main()
