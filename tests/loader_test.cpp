// Контракт загрузчика (IModelLoader → SceneData), без OpenGL:
//  quad   — структура сцены: ноды, меш, материал, embedded-текстура, UV в [0,1];
//  pillar — мир Z-up: колонна из GLB (в т.ч. с поворотом Blender в корне)
//           после обхода нодов стоит вдоль Z (те же числа, что orientation_test).
#include "assimp_loader.hpp"
#include "scene_data.hpp"

#include <cmath>
#include <cstdio>
#include <string>

// Глобальные матрицы нодов: обход дерева с накоплением трансформаций.
static void globals(const SceneData& s, int i, const glm::mat4& parent,
                    std::vector<glm::mat4>& out) {
    const glm::mat4 world = parent * s.nodes[i].transform;
    out[i] = world;
    for (int c : s.nodes[i].children) globals(s, c, world, out);
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: loader_test <model.glb> <quad|pillar>\n");
        return 1;
    }
    const std::string mode = argv[2];
    AssimpLoader loader;
    SceneData scene;
    std::string error;
    if (!loader.load(argv[1], scene, error)) {
        std::fprintf(stderr, "load failed: %s\n", error.c_str());
        return 1;
    }

    bool ok = false;
    if (mode == "quad") {
        // Структура: корень (синтетический, с конвертацией осей), один
        // меш-квад, материал с embedded-текстурой.
        const bool structure = !scene.nodes.empty() &&
                               scene.root >= 0 &&
                               scene.root < static_cast<int>(scene.nodes.size()) &&
                               scene.meshes.size() == 1 &&
                               scene.meshes[0].vertices.size() == 4 &&
                               scene.meshes[0].indices.size() == 6;
        const SceneMesh& m = scene.meshes[0];
        const bool material = m.material >= 0 &&
                              m.material < static_cast<int>(scene.materials.size()) &&
                              scene.materials[m.material].texture >= 0;
        bool texture = false, uv = true;
        if (material) {
            const int t = scene.materials[m.material].texture;
            texture = t < static_cast<int>(scene.textures.size()) &&
                      scene.textures[t].compressed && !scene.textures[t].bytes.empty();
        }
        for (const Vertex& v : m.vertices) {
            if (v.uv.x < 0.0f || v.uv.x > 1.0f || v.uv.y < 0.0f || v.uv.y > 1.0f) uv = false;
        }
        std::printf("structure=%d material=%d texture=%d uv=%d\n",
                    structure, material, texture, uv);
        ok = structure && material && texture && uv;
    } else if (mode == "pillar") {
        // Z-up контракт: AABB колонны в мировых координатах (bind-поза).
        std::vector<glm::mat4> g(scene.nodes.size(), glm::mat4(1.0f));
        globals(scene, scene.root, glm::mat4(1.0f), g);
        glm::vec3 mn(1e9f), mx(-1e9f);
        for (size_t ni = 0; ni < scene.nodes.size(); ++ni) {
            for (int mi : scene.nodes[ni].meshes) {
                for (const Vertex& v : scene.meshes[mi].vertices) {
                    const glm::vec3 p = glm::vec3(g[ni] * glm::vec4(v.position, 1.0f));
                    mn = glm::min(mn, p);
                    mx = glm::max(mx, p);
                }
            }
        }
        const glm::vec3 size = mx - mn;
        std::printf("aabb size: x=%.3f y=%.3f z=%.3f\n", size.x, size.y, size.z);
        ok = size.z > 1.9f && size.x < 0.6f && size.y < 0.6f;
    } else {
        std::fprintf(stderr, "unknown mode: %s\n", mode.c_str());
        return 1;
    }
    std::printf(ok ? "PASS: контракт загрузчика соблюдён\n" : "FAIL: контракт нарушен\n");
    return ok ? 0 : 1;
}
