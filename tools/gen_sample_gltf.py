#!/usr/bin/env python3
"""Generate a small, self-authored glTF 2.0 sample model for Lumina.

Why this exists rather than committing a third-party model: no asset licensing
to reason about, and the output is reproducible from source. A torus is used
rather than a cube because its smooth, curved normals are what actually
exercise the Blinn-Phong lighting — a cube's flat faces reveal very little.

The buffer is embedded as a base64 data URI so the result is a SINGLE .gltf
file with no sidecar .bin, which keeps the assets directory tidy.

Usage:
    python3 tools/gen_sample_gltf.py assets/models/torus.gltf
"""

import base64
import json
import math
import struct
import sys

MAJOR_SEGMENTS = 32   # around the ring
MINOR_SEGMENTS = 16   # around the tube
MAJOR_RADIUS = 1.0
MINOR_RADIUS = 0.38

# glTF component type / target constants
FLOAT = 5126
UNSIGNED_SHORT = 5123
ARRAY_BUFFER = 34962
ELEMENT_ARRAY_BUFFER = 34963


def build_torus():
    """Return (positions, normals, uvs, indices) for a UV torus.

    The seam rings (i == MAJOR_SEGMENTS, j == MINOR_SEGMENTS) are duplicated so
    UVs can run 0..1 without wrapping — the same reason a textured cube needs 24
    vertices instead of 8.
    """
    positions, normals, uvs, indices = [], [], [], []

    for i in range(MAJOR_SEGMENTS + 1):
        u = (i / MAJOR_SEGMENTS) * math.tau
        cos_u, sin_u = math.cos(u), math.sin(u)
        for j in range(MINOR_SEGMENTS + 1):
            v = (j / MINOR_SEGMENTS) * math.tau
            cos_v, sin_v = math.cos(v), math.sin(v)

            # Outward normal of the tube surface at (u, v).
            nx, ny, nz = cos_v * cos_u, sin_v, cos_v * sin_u
            # Surface point = tube centre + minor radius along that normal.
            px = (MAJOR_RADIUS + MINOR_RADIUS * cos_v) * cos_u
            py = MINOR_RADIUS * sin_v
            pz = (MAJOR_RADIUS + MINOR_RADIUS * cos_v) * sin_u

            positions.append((px, py, pz))
            normals.append((nx, ny, nz))
            uvs.append((i / MAJOR_SEGMENTS * 4.0, j / MINOR_SEGMENTS))

    stride = MINOR_SEGMENTS + 1
    for i in range(MAJOR_SEGMENTS):
        for j in range(MINOR_SEGMENTS):
            a = i * stride + j
            b = (i + 1) * stride + j
            c = (i + 1) * stride + (j + 1)
            d = i * stride + (j + 1)
            # Counter-clockwise seen from outside, so back-face culling keeps them.
            indices.extend((a, b, c, a, c, d))

    return positions, normals, uvs, indices


def main():
    out_path = sys.argv[1] if len(sys.argv) > 1 else "assets/models/torus.gltf"
    positions, normals, uvs, indices = build_torus()

    pos_bytes = b"".join(struct.pack("<3f", *p) for p in positions)
    nrm_bytes = b"".join(struct.pack("<3f", *n) for n in normals)
    uv_bytes = b"".join(struct.pack("<2f", *t) for t in uvs)
    idx_bytes = b"".join(struct.pack("<H", i) for i in indices)

    # Offsets must respect each accessor's component alignment; laying the
    # float data first keeps every offset a multiple of 4.
    pos_off = 0
    nrm_off = pos_off + len(pos_bytes)
    uv_off = nrm_off + len(nrm_bytes)
    idx_off = uv_off + len(uv_bytes)
    blob = pos_bytes + nrm_bytes + uv_bytes + idx_bytes

    # POSITION accessors are required by the spec to carry min/max.
    xs = [p[0] for p in positions]
    ys = [p[1] for p in positions]
    zs = [p[2] for p in positions]

    gltf = {
        "asset": {"version": "2.0", "generator": "lumina gen_sample_gltf.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "name": "Torus"}],
        "meshes": [{
            "name": "Torus",
            "primitives": [{
                "attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
                "indices": 3,
                "material": 0,
                "mode": 4,  # TRIANGLES
            }],
        }],
        "materials": [{
            "name": "TorusMaterial",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.85, 0.72, 0.45, 1.0],
                "metallicFactor": 0.0,
                "roughnessFactor": 0.45,
            },
        }],
        "buffers": [{
            "byteLength": len(blob),
            "uri": "data:application/octet-stream;base64,"
                   + base64.b64encode(blob).decode("ascii"),
        }],
        "bufferViews": [
            {"buffer": 0, "byteOffset": pos_off, "byteLength": len(pos_bytes),
             "target": ARRAY_BUFFER},
            {"buffer": 0, "byteOffset": nrm_off, "byteLength": len(nrm_bytes),
             "target": ARRAY_BUFFER},
            {"buffer": 0, "byteOffset": uv_off, "byteLength": len(uv_bytes),
             "target": ARRAY_BUFFER},
            {"buffer": 0, "byteOffset": idx_off, "byteLength": len(idx_bytes),
             "target": ELEMENT_ARRAY_BUFFER},
        ],
        "accessors": [
            {"bufferView": 0, "componentType": FLOAT, "count": len(positions),
             "type": "VEC3",
             "min": [min(xs), min(ys), min(zs)],
             "max": [max(xs), max(ys), max(zs)]},
            {"bufferView": 1, "componentType": FLOAT, "count": len(normals),
             "type": "VEC3"},
            {"bufferView": 2, "componentType": FLOAT, "count": len(uvs),
             "type": "VEC2"},
            {"bufferView": 3, "componentType": UNSIGNED_SHORT,
             "count": len(indices), "type": "SCALAR"},
        ],
    }

    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(gltf, f, separators=(",", ":"))

    print(f"wrote {out_path}: {len(positions)} vertices, "
          f"{len(indices)} indices, {len(blob)} bytes of buffer data")


if __name__ == "__main__":
    main()
