#!/usr/bin/env python3
"""Генерирует минимальный GLB: квад с UV (0,0)-(1,1) и встроенной PNG-текстурой.

Верхняя половина текстуры красная, нижняя синяя. В glTF UV (0,0) — левый
ВЕРХНИЙ угол изображения, поэтому верх квада (v=1) должен быть синим,
низ (v=0) — красным.
"""
import json
import struct
import sys
import zlib


def make_png(width, height, rows):
    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + bytes(row) for row in rows)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw))
        + chunk(b"IEND", b"")
    )


def main(out_path):
    positions = [(-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0)]
    uvs = [(0, 0), (1, 0), (1, 1), (0, 1)]
    indices = [0, 1, 2, 0, 2, 3]

    pos_bin = b"".join(struct.pack("<3f", *p) for p in positions)
    uv_bin = b"".join(struct.pack("<2f", *t) for t in uvs)
    idx_bin = struct.pack("<6H", *indices)
    png = make_png(2, 2, [[255, 0, 0, 255, 0, 0], [0, 0, 255, 0, 0, 255]])

    def pad4(b, fill=b"\x00"):
        return b + fill * (-len(b) % 4)

    bin_blob = pad4(pos_bin) + pad4(uv_bin) + pad4(idx_bin) + pad4(png)
    off_uv = len(pad4(pos_bin))
    off_idx = off_uv + len(pad4(uv_bin))
    off_img = off_idx + len(pad4(idx_bin))

    gltf = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 1},
                                     "indices": 2, "material": 0}]}],
        "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}],
        "textures": [{"source": 0}],
        "images": [{"bufferView": 3, "mimeType": "image/png"}],
        "buffers": [{"byteLength": len(bin_blob)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": len(pos_bin)},
            {"buffer": 0, "byteOffset": off_uv, "byteLength": len(uv_bin)},
            {"buffer": 0, "byteOffset": off_idx, "byteLength": len(idx_bin)},
            {"buffer": 0, "byteOffset": off_img, "byteLength": len(png)},
        ],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": 4, "type": "VEC3",
             "min": [-1, -1, 0], "max": [1, 1, 0]},
            {"bufferView": 1, "componentType": 5126, "count": 4, "type": "VEC2"},
            {"bufferView": 2, "componentType": 5123, "count": 6, "type": "SCALAR"},
        ],
    }

    json_chunk = pad4(json.dumps(gltf).encode(), b" ")
    total = 12 + 8 + len(json_chunk) + 8 + len(bin_blob)
    glb = (
        struct.pack("<III", 0x46546C67, 2, total)
        + struct.pack("<II", len(json_chunk), 0x4E4F534A) + json_chunk
        + struct.pack("<II", len(bin_blob), 0x004E4942) + bin_blob
    )
    with open(out_path, "wb") as f:
        f.write(glb)
    print(f"written {out_path} ({len(glb)} bytes)")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "test_quad.glb")
