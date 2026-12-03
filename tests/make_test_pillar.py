#!/usr/bin/env python3
"""Генерирует GLB «колонны» 0.5 x 0.5 x 2 для проверки мировых осей.

Варианты:
  yup    — колонна вытянута вдоль Y (обычный glTF, единичные ноды);
  blender — колонна вытянута вдоль Z в данных меша, а корневой нод повёрнут
            на -90° вокруг X (так Blender экспортирует Z-up сцену в Y-up glTF).

В обоих случаях во вьюпорте (Z-up) колонна должна стоять вдоль Z.
"""
import json
import struct
import sys


def box(hx, hy, hz):
    verts = [
        (-hx, -hy, -hz), (hx, -hy, -hz), (hx, hy, -hz), (-hx, hy, -hz),
        (-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz),
    ]
    quads = [
        (0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4),
        (2, 3, 7, 6), (1, 2, 6, 5), (3, 0, 4, 7),
    ]
    idx = []
    for a, b, c, d in quads:
        idx += [a, b, c, a, c, d]
    return verts, idx


def write_glb(out_path, verts, idx, root_rotation=None):
    pos_bin = b"".join(struct.pack("<3f", *p) for p in verts)
    idx_bin = struct.pack(f"<{len(idx)}H", *idx)

    def pad4(b):
        return b + b"\x00" * (-len(b) % 4)

    bin_blob = pad4(pos_bin) + pad4(idx_bin)
    off_idx = len(pad4(pos_bin))
    node = {"mesh": 0, "name": "Pillar"}
    root = {"name": "RootNode", "children": [1]}
    if root_rotation:
        root["rotation"] = root_rotation
    gltf = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [root, node],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "indices": 1}]}],
        "buffers": [{"byteLength": len(bin_blob)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": len(pos_bin)},
            {"buffer": 0, "byteOffset": off_idx, "byteLength": len(idx_bin)},
        ],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": len(verts), "type": "VEC3",
             "min": [min(v[i] for v in verts) for i in range(3)],
             "max": [max(v[i] for v in verts) for i in range(3)]},
            {"bufferView": 1, "componentType": 5123, "count": len(idx), "type": "SCALAR"},
        ],
    }
    json_chunk = pad4(json.dumps(gltf).encode())
    json_chunk = json_chunk + b" " * (-len(json_chunk) % 4)
    total = 12 + 8 + len(json_chunk) + 8 + len(bin_blob)
    glb = (
        struct.pack("<III", 0x46546C67, 2, total)
        + struct.pack("<II", len(json_chunk), 0x4E4F534A) + json_chunk
        + struct.pack("<II", len(bin_blob), 0x004E4942) + bin_blob
    )
    with open(out_path, "wb") as f:
        f.write(glb)
    print(f"written {out_path}")


def main():
    mode, out_path = sys.argv[1], sys.argv[2]
    if mode == "yup":
        verts, idx = box(0.25, 1.0, 0.25)
        write_glb(out_path, verts, idx)
    elif mode == "blender":
        verts, idx = box(0.25, 0.25, 1.0)
        s = 0.7071067811865476
        write_glb(out_path, verts, idx, root_rotation=[-s, 0.0, 0.0, s])
    else:
        raise SystemExit(f"unknown mode: {mode}")


if __name__ == "__main__":
    main()
