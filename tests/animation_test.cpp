// Анимации на уровне математики (без OpenGL): загрузчик → SceneData →
// AnimationPlayer → глобальные матрицы нодов и палитра костей.
//  node — нодовая анимация: куб поднимается на +2 по Z за 1 с (Z-up мир);
//         плюс тайминг плеера (update/loop/seek).
//  skin — скиннинг: правая половина квада привязана к Joint1 и поднимается
//         на +1 по Z за 1 с; левая (кость 0) неподвижна.
#include "animation.hpp"
#include "assimp_loader.hpp"
#include "scene_data.hpp"

#include <cmath>
#include <cstdio>
#include <string>

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }
static bool near3(const glm::vec3& v, float x, float y, float z) {
    return near(v.x, x) && near(v.y, y) && near(v.z, z);
}

// Мировая позиция вершины скинованного меша: Σ вес × палитра[кость] × вершина.
static glm::vec3 skinned_pos(const SceneData& s, const std::vector<glm::mat4>& globals,
                             int mesh_index, int vertex_index) {
    const SceneMesh& m = s.meshes[mesh_index];
    const Vertex& v = m.vertices[vertex_index];
    glm::vec4 out(0.0f);
    for (int k = 0; k < 4; ++k) {
        if (v.weights[k] == 0.0f) continue;
        const SceneBone& bone = m.bones[v.bones[k]];
        const glm::mat4 pal = globals[bone.node] * bone.offset;
        out += v.weights[k] * (pal * glm::vec4(v.position, 1.0f));
    }
    return glm::vec3(out);
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: animation_test <anim.glb> <node|skin>\n");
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
    AnimationPlayer player;
    player.set_clips(&scene.animations);
    if (!player.has_clips()) {
        std::fprintf(stderr, "FAIL: клипы не загружены\n");
        return 1;
    }
    std::vector<glm::mat4> globals(scene.nodes.size(), glm::mat4(1.0f));
    bool ok = false;

    if (mode == "node") {
        // Нод с мешем (куб) — цель анимации translation.
        int box = -1;
        for (size_t i = 0; i < scene.nodes.size(); ++i) {
            if (!scene.nodes[i].meshes.empty()) { box = static_cast<int>(i); break; }
        }
        const double dur = player.clip()->duration;
        player.time = 0.0;
        player.evaluate(scene.nodes, scene.root, globals);
        const glm::vec3 t0 = glm::vec3(globals[box][3]);
        player.time = dur;
        player.evaluate(scene.nodes, scene.root, globals);
        const glm::vec3 t1 = glm::vec3(globals[box][3]);
        std::printf("t0=(%.3f,%.3f,%.3f) t1=(%.3f,%.3f,%.3f) dur=%.3f\n",
                    t0.x, t0.y, t0.z, t1.x, t1.y, t1.z, dur);
        // Тайминг: шаг, зацикливание, перемотка.
        player.time = 0.0;
        player.playing = true;
        player.update(0.5);
        const bool half = near(static_cast<float>(player.time), 0.5f);
        player.update(0.75);  // 1.25 → по кругу 0.25
        const bool wrapped = near(static_cast<float>(player.time), 0.25f);
        player.seek(99.0);
        const bool clamped = near(static_cast<float>(player.time), static_cast<float>(dur));
        std::printf("half=%d wrapped=%d clamped=%d\n", half, wrapped, clamped);
        ok = box >= 0 && near(dur, 1.0f) &&
             near3(t0, 0, 0, 0) && near3(t1, 0, 0, 2) && half && wrapped && clamped;
    } else if (mode == "skin") {
        // Скинованный меш: 2 кости, правые вершины поднимаются на +1 по Z.
        int skinned = -1;
        for (size_t i = 0; i < scene.meshes.size(); ++i) {
            if (scene.meshes[i].bones.size() == 2) { skinned = static_cast<int>(i); break; }
        }
        if (skinned < 0) {
            std::fprintf(stderr, "FAIL: скинованный меш не найден\n");
            return 1;
        }
        player.time = 0.0;
        player.evaluate(scene.nodes, scene.root, globals);
        const glm::vec3 r0 = skinned_pos(scene, globals, skinned, 2);  // правая верхняя
        const glm::vec3 l0 = skinned_pos(scene, globals, skinned, 0);  // левая нижняя
        player.time = player.clip()->duration;
        player.evaluate(scene.nodes, scene.root, globals);
        const glm::vec3 r1 = skinned_pos(scene, globals, skinned, 2);
        const glm::vec3 l1 = skinned_pos(scene, globals, skinned, 0);
        std::printf("right t0=(%.3f,%.3f,%.3f) t1=(%.3f,%.3f,%.3f)\n",
                    r0.x, r0.y, r0.z, r1.x, r1.y, r1.z);
        std::printf("left  t0=(%.3f,%.3f,%.3f) t1=(%.3f,%.3f,%.3f)\n",
                    l0.x, l0.y, l0.z, l1.x, l1.y, l1.z);
        ok = near3(r0, 2, 0, 0.5f) && near3(r1, 2, 0, 1.5f) &&
             near3(l0, 0, 0, -0.5f) && near3(l1, 0, 0, -0.5f);
    } else {
        std::fprintf(stderr, "unknown mode: %s\n", mode.c_str());
        return 1;
    }
    std::printf(ok ? "PASS: анимация считается корректно\n" : "FAIL: ошибка анимации\n");
    return ok ? 0 : 1;
}
