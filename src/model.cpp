#include "model.hpp"
#include "model_loader.hpp"
#include "texture.hpp"

#include <cstddef>   // offsetof
#include <iostream>
#include <limits>

// ---------------------------------------------------------------------------
// Mesh
// ---------------------------------------------------------------------------

void Mesh::draw() const {
    if (has_texture) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
    }
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, index_count, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void Mesh::destroy() {
    if (ebo) glDeleteBuffers(1, &ebo);
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = vbo = ebo = 0;
    texture = 0;
    has_texture = false;
    bones.clear();
    bone_palette.clear();
    uv.clear();
    indices.clear();
    skinned = false;
    node = -1;
}

// ---------------------------------------------------------------------------
// Model
// ---------------------------------------------------------------------------

void Model::clear() {
    for (auto& m : meshes) m.destroy();
    meshes.clear();
    for (GLuint tex : textures_gl) {
        if (tex) glDeleteTextures(1, &tex);
    }
    textures_gl.clear();
    nodes.clear();
    clips.clear();
    node_globals.clear();
    player.set_clips(nullptr);
    player.playing = false;
    root = 0;
    path.clear();
}

ModelStats Model::stats() const {
    ModelStats st;
    st.objects = meshes.size();
    for (const Mesh& m : meshes) {
        st.triangles += static_cast<std::size_t>(m.index_count) / 3;
    }
    for (GLuint tex : textures_gl) {
        if (tex) ++st.textures;
    }
    return st;
}

bool Model::load(const std::string& file) {
    // Загрузчик выбирается фабрикой (единственное место знания о Assimp).
    const std::unique_ptr<IModelLoader> loader = create_model_loader();
    SceneData scene;
    std::string error;
    if (!loader->load(file, scene, error)) {
        std::cerr << error << std::endl;
        return false;
    }
    clear();
    path = file;
    return build_from_scene(std::move(scene));
}

bool Model::build_from_scene(SceneData&& scene) {
    nodes = std::move(scene.nodes);
    root = scene.root;
    clips = std::move(scene.animations);
    player.set_clips(&clips);

    // Текстуры: сжатые байты декодирует stb (с переворотом строк),
    // сырые RGBA загружаются с переворотом — обе конвенции дают v=0 снизу.
    textures_gl.reserve(scene.textures.size());
    for (const SceneTexture& tex : scene.textures) {
        GLuint id = 0;
        if (tex.compressed) {
            id = load_texture_memory(tex.bytes.data(), static_cast<int>(tex.bytes.size()));
        } else {
            id = upload_rgba_flipped(tex.width, tex.height, tex.bytes.data());
        }
        textures_gl.push_back(id);
    }

    // Bind-поза: глобальные матрицы из статических трансформаций нодов.
    node_globals.assign(nodes.size(), glm::mat4(1.0f));
    if (!nodes.empty()) {
        std::vector<glm::mat4> locals;
        locals.reserve(nodes.size());
        for (const SceneNode& n : nodes) locals.push_back(n.transform);
        compute_node_globals(nodes, root, locals, node_globals);
    }

    // Меши: один GL-меш на каждую ссылку «нод → меш» (как и раньше).
    aabb_min = glm::vec3(std::numeric_limits<float>::max());
    aabb_max = glm::vec3(std::numeric_limits<float>::lowest());
    for (size_t ni = 0; ni < nodes.size(); ++ni) {
        for (int mi : nodes[ni].meshes) {
            const SceneMesh& sm = scene.meshes[mi];
            GLuint tex = 0;
            glm::vec3 albedo{0.82f, 0.82f, 0.85f};
            if (sm.material >= 0 && sm.material < static_cast<int>(scene.materials.size())) {
                const SceneMaterial& mat = scene.materials[sm.material];
                albedo = mat.albedo;
                if (mat.texture >= 0 && mat.texture < static_cast<int>(textures_gl.size())) {
                    tex = textures_gl[mat.texture];
                }
            }
            Mesh mesh = upload(sm.vertices, sm.indices, tex, albedo);
            mesh.node = static_cast<int>(ni);
            mesh.skinned = !sm.bones.empty();
            mesh.bones = sm.bones;
            mesh.bone_palette.assign(sm.bones.size(), glm::mat4(1.0f));

            // AABB — по bind-позе в мировых координатах (для вписывания камеры).
            const glm::mat4& world = node_globals[ni];
            for (const Vertex& v : sm.vertices) {
                const glm::vec3 p = glm::vec3(world * glm::vec4(v.position, 1.0f));
                aabb_min = glm::min(aabb_min, p);
                aabb_max = glm::max(aabb_max, p);
            }
            meshes.push_back(std::move(mesh));
        }
    }
    if (meshes.empty()) {
        std::cerr << "Модель не содержит треугольников: " << path << std::endl;
        return false;
    }
    update_pose();
    return true;
}

void Model::update_pose() {
    // Глобальные матрицы текущей позы: плеер переопределяет локальные
    // трансформации каналами клипа (без клипов — bind-поза).
    if (!nodes.empty()) {
        player.evaluate(nodes, root, node_globals);
    }
    // Палитра костей каждого скинованного меша: global(нод кости) × offset.
    for (Mesh& mesh : meshes) {
        if (!mesh.skinned) continue;
        for (size_t b = 0; b < mesh.bones.size(); ++b) {
            const SceneBone& bone = mesh.bones[b];
            const glm::mat4 global = (bone.node >= 0 && bone.node < static_cast<int>(node_globals.size()))
                ? node_globals[bone.node] : glm::mat4(1.0f);
            mesh.bone_palette[b] = global * bone.offset;
        }
    }
}

glm::mat4 Model::mesh_transform(const Mesh& mesh) const {
    // Скинованный меш: вершины деформирует палитра (уже в мировых координатах),
    // дополнительная матрица нода не нужна. Остальные — матрица их нода.
    if (mesh.skinned) return glm::mat4(1.0f);
    if (mesh.node >= 0 && mesh.node < static_cast<int>(node_globals.size())) {
        return node_globals[mesh.node];
    }
    return glm::mat4(1.0f);
}

void Model::draw() const {
    for (const auto& m : meshes) m.draw();
}

Mesh Model::upload(const std::vector<Vertex>& vertices,
                   const std::vector<unsigned>& indices,
                   GLuint texture,
                   const glm::vec3& albedo) {
    Mesh mesh;
    mesh.index_count = static_cast<GLsizei>(indices.size());
    mesh.texture = texture;
    mesh.has_texture = texture != 0;
    mesh.albedo = albedo;

    // CPU-копия UV/индексов для сцены UV-развёртки (U): сами вершины уходят
    // в GPU и не сохраняются, а развёртке нужны UV треугольников на CPU.
    mesh.uv.reserve(vertices.size());
    for (const Vertex& v : vertices) mesh.uv.push_back(v.uv);
    mesh.indices = indices;

    // VAO запоминает формат вершин: атрибут 0 = позиция, 1 = нормаль, 2 = UV,
    // 3 = индексы костей (ivec4), 4 = веса костей (vec4).
    // GLsizei/offsetof задают шаг (sizeof(Vertex)) и смещение каждого поля.
    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glGenBuffers(1, &mesh.ebo);
    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned), indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
    glEnableVertexAttribArray(3);
    glVertexAttribIPointer(3, 4, GL_INT, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, bones)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, weights)));
    glBindVertexArray(0);
    return mesh;
}
