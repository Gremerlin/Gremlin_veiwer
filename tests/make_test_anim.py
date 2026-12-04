#!/usr/bin/env python3
"""Генерирует тестовые анимированные GLB (без зависимостей).

Два ассета:
  node — куб под нодом с анимацией translation: (0,0,0) → (0,2,0) за 1 с
         (glTF Y-up; после конвертации загрузчика движение вдоль Z).
  skin — скинованный квад с двумя костями: правая половина привязана к
         Joint1, который поднимается на +1 по Y за 1 с. Проверяет палитру
         костей (offset-матрицы) и GPU-скиннинг на уровне математики.

Запуск: python3 tests/make_test_anim.py node tests/test_anim_node.glb
        python3 tests/make_test_anim.py skin tests/test_anim_skin.glb
"""
import json
import struct
import sys


def pad4(b, fill=b"\x00"):
    return b + fill * (-len(b) % 4)


class Bin:
    """Накопитель бинарного чанка: bufferViews/accessors создаются по мере добавления."""

    def __init__(self):
        self.blob = b""
        self.views = []
        self.accessors = []

    def add(self, data, component_type, count, typ, minmax=None):
        data = pad4(data)
        self.views.append({"buffer": 0, "byteOffset": len(self.blob), "byteLength": len(data)})
        self.blob += data
        acc = {"bufferView": len(self.views) - 1, "componentType": component_type,
               "count": count, "type": typ}
        if minmax:
            acc["min"], acc["max"] = minmax
        self.accessors.append(acc)
        return len(self.accessors) - 1


def write_glb(path, gltf, blob):
    json_chunk = pad4(json.dumps(gltf).encode(), b" ")
    total = 12 + 8 + len(json_chunk) + 8 + len(blob)
    glb = (struct.pack("<III", 0x46546C67, 2, total)
           + struct.pack("<II", len(json_chunk), 0x4E4F534A) + json_chunk
           + struct.pack("<II", len(blob), 0x004E4942) + blob)
    with open(path, "wb") as f:
        f.write(glb)
    print(f"written {path} ({len(glb)} bytes)")


def f32(vals):
    return b"".join(struct.pack("<f", v) for v in vals)


def vec3s(rows):
    return b"".join(struct.pack("<3f", *r) for r in rows)


def make_node(path):
    # Единичный куб (8 вершин, 12 треугольников) под анимированным нодом.
    p = [(-0.5, -0.5, -0.5), (0.5, -0.5, -0.5), (0.5, 0.5, -0.5), (-0.5, 0.5, -0.5),
         (-0.5, -0.5, 0.5), (0.5, -0.5, 0.5), (0.5, 0.5, 0.5), (-0.5, 0.5, 0.5)]
    idx = [0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6, 0, 4, 5, 0, 5, 1,
           1, 5, 6, 1, 6, 2, 2, 6, 7, 2, 7, 3, 3, 7, 4, 3, 4, 0]
    b = Bin()
    pos = b.add(vec3s(p), 5126, 8, "VEC3", ([-0.5] * 3, [0.5] * 3))
    ind = b.add(struct.pack(f"<{len(idx)}H", *idx), 5123, len(idx), "SCALAR")
    times = b.add(f32([0.0, 1.0]), 5126, 2, "SCALAR", ([0.0], [1.0]))
    trans = b.add(vec3s([(0, 0, 0), (0, 2, 0)]), 5126, 2, "VEC3")
    gltf = {
        "asset": {"version": "2.0"},
        "scene": 0, "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "Box", "mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": pos}, "indices": ind}]}],
        "animations": [{
            "name": "Move",
            "samplers": [{"input": times, "output": trans, "interpolation": "LINEAR"}],
            "channels": [{"sampler": 0, "target": {"node": 0, "path": "translation"}}],
        }],
        "buffers": [{"byteLength": len(b.blob)}],
        "bufferViews": b.views, "accessors": b.accessors,
    }
    write_glb(path, gltf, b.blob)


def make_skin(path):
    # Квад вдоль X: левые вершины (x=0) — кость 0, правые (x=2) — кость 1.
    # Joint0 в начале координат, Joint1 — дочерний со смещением (1,0,0).
    # Анимация: Joint1 поднимается на +1 по Y за 1 с.
    p = [(0, -0.5, 0), (2, -0.5, 0), (2, 0.5, 0), (0, 0.5, 0)]
    idx = [0, 1, 2, 0, 2, 3]
    joints = [(0, 0, 0, 0), (1, 0, 0, 0), (1, 0, 0, 0), (0, 0, 0, 0)]
    weights = [(1, 0, 0, 0)] * 4
    # inverse bind matrices: Joint0 global = I; Joint1 global = T(1,0,0).
    ibm0 = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
    ibm1 = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -1, 0, 0, 1]
    b = Bin()
    pos = b.add(vec3s(p), 5126, 4, "VEC3", ([0, -0.5, 0], [2, 0.5, 0]))
    ind = b.add(struct.pack("<6H", *idx), 5123, 6, "SCALAR")
    jnt = b.add(b"".join(struct.pack("<4H", *j) for j in joints), 5123, 4, "VEC4")
    wgt = b.add(b"".join(struct.pack("<4f", *w) for w in weights), 5126, 4, "VEC4")
    ibm = b.add(f32(ibm0 + ibm1), 5126, 2, "MAT4")
    times = b.add(f32([0.0, 1.0]), 5126, 2, "SCALAR", ([0.0], [1.0]))
    trans = b.add(vec3s([(1, 0, 0), (1, 1, 0)]), 5126, 2, "VEC3")
    gltf = {
        "asset": {"version": "2.0"},
        "scene": 0, "scenes": [{"nodes": [0, 3]}],
        "nodes": [
            {"name": "Armature", "children": [1]},
            {"name": "Joint0", "children": [2]},
            {"name": "Joint1", "translation": [1, 0, 0]},
            {"name": "SkinnedQuad", "mesh": 0, "skin": 0},
        ],
        "meshes": [{"primitives": [{"attributes": {"POSITION": pos, "JOINTS_0": jnt,
                                                   "WEIGHTS_0": wgt}, "indices": ind}]}],
        "skins": [{"joints": [1, 2], "inverseBindMatrices": ibm, "skeleton": 1}],
        "animations": [{
            "name": "Lift",
            "samplers": [{"input": times, "output": trans, "interpolation": "LINEAR"}],
            "channels": [{"sampler": 0, "target": {"node": 2, "path": "translation"}}],
        }],
        "buffers": [{"byteLength": len(b.blob)}],
        "bufferViews": b.views, "accessors": b.accessors,
    }
    write_glb(path, gltf, b.blob)


if __name__ == "__main__":
    mode = sys.argv[1] if len(sys.argv) > 1 else "node"
    out = sys.argv[2] if len(sys.argv) > 2 else f"test_anim_{mode}.glb"
    if mode == "node":
        make_node(out)
    elif mode == "skin":
        make_skin(out)
    else:
        sys.exit(f"unknown mode: {mode}")
