#include "model.hpp"
#include "texture.hpp"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cstddef>   // offsetof
#include <cstdlib>   // std::atoi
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
}

// ---------------------------------------------------------------------------
// Вспомогательное: матрица Assimp → матрица GLM.
// aiMatrix4x4 хранит элементы по строкам (a1..d4), GLM — по столбцам,
// поэтому при переносе строки и столбцы меняются местами.
// ---------------------------------------------------------------------------
static glm::mat4 to_glm(const aiMatrix4x4& m) {
    return glm::mat4(m.a1, m.b1, m.c1, m.d1,
                     m.a2, m.b2, m.c2, m.d2,
                     m.a3, m.b3, m.c3, m.d3,
                     m.a4, m.b4, m.c4, m.d4);
}

// ---------------------------------------------------------------------------
// Model
// ---------------------------------------------------------------------------

void Model::clear() {
    for (auto& m : meshes) m.destroy();
    meshes.clear();
    for (auto& kv : texture_cache) {
        if (kv.second) glDeleteTextures(1, &kv.second);
    }
    texture_cache.clear();
    path.clear();
}

bool Model::load(const std::string& file) {
    Assimp::Importer importer;
    // Постобработка: триангуляция, сглаженные нормали, тангенсы,
    // склейка одинаковых вершин, оптимизация кэша, приведение UV.
    const aiScene* scene = importer.ReadFile(
        file,
        aiProcess_Triangulate |
        aiProcess_GenSmoothNormals |
        aiProcess_CalcTangentSpace |
        aiProcess_JoinIdenticalVertices |
        aiProcess_ImproveCacheLocality |
        aiProcess_TransformUVCoords);

    if (!scene || !scene->mRootNode || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE)) {
        std::cerr << "Assimp: " << importer.GetErrorString() << std::endl;
        return false;
    }

    clear();
    path = file;
    // Папка модели — для разрешения относительных ссылок на текстуры.
    const auto slash = file.find_last_of("/\\");
    const std::string dir = (slash == std::string::npos) ? "." : file.substr(0, slash);

    aabb_min = glm::vec3(std::numeric_limits<float>::max());
    aabb_max = glm::vec3(std::numeric_limits<float>::lowest());
    process_node(scene->mRootNode, scene, dir, glm::mat4(1.0f));
    if (meshes.empty()) {
        std::cerr << "Модель не содержит треугольников: " << file << std::endl;
        return false;
    }
    return true;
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

    // VAO запоминает формат вершин: атрибут 0 = позиция, 1 = нормаль, 2 = UV.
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
    glBindVertexArray(0);
    return mesh;
}

void Model::process_node(const aiNode* node, const aiScene* scene, const std::string& dir,
                         const glm::mat4& parent) {
    // Blender и другие DCC кладут поворот мировых осей в корневой нод —
    // без накопления нодовых трансформаций модель ложится на бок.
    const glm::mat4 world = parent * to_glm(node->mTransformation);
    for (unsigned i = 0; i < node->mNumMeshes; ++i) {
        meshes.push_back(process_mesh(scene->mMeshes[node->mMeshes[i]], scene, dir, world));
    }
    for (unsigned i = 0; i < node->mNumChildren; ++i) {
        process_node(node->mChildren[i], scene, dir, world);
    }
}

Mesh Model::process_mesh(const aiMesh* mesh, const aiScene* scene, const std::string& dir,
                         const glm::mat4& transform) {
    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
    vertices.reserve(mesh->mNumVertices);
    // Нормали трансформируются inverse-transpose матрицей: иначе при
    // неравномерном масштабе они перестанут быть перпендикулярны поверхности.
    const glm::mat3 normal_mat = glm::transpose(glm::inverse(glm::mat3(transform)));
    for (unsigned i = 0; i < mesh->mNumVertices; ++i) {
        Vertex v;
        const glm::vec3 p = glm::vec3(transform * glm::vec4(
            mesh->mVertices[i].x, mesh->mVertices[i].y, mesh->mVertices[i].z, 1.0f));
        v.position = to_blender(p);
        if (mesh->HasNormals()) {
            const glm::vec3 n = normal_mat * glm::vec3(
                mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z);
            v.normal = glm::normalize(to_blender(n));
        } else {
            v.normal = {0.0f, 0.0f, 1.0f};
        }
        if (mesh->mTextureCoords[0]) {
            v.uv = {mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y};
        } else {
            v.uv = {0.0f, 0.0f};
        }
        aabb_min = glm::min(aabb_min, v.position);
        aabb_max = glm::max(aabb_max, v.position);
        vertices.push_back(v);
    }
    for (unsigned i = 0; i < mesh->mNumFaces; ++i) {
        const aiFace& face = mesh->mFaces[i];
        for (unsigned j = 0; j < face.mNumIndices; ++j) {
            indices.push_back(face.mIndices[j]);
        }
    }

    // Материал: текстура базового цвета + albedo. Если текстура есть,
    // albedo по умолчанию белый (чтобы не тонировать картинку).
    GLuint tex = 0;
    glm::vec3 albedo{0.82f, 0.82f, 0.85f};
    if (mesh->mMaterialIndex >= 0) {
        const aiMaterial* mat = scene->mMaterials[mesh->mMaterialIndex];
        tex = load_material_texture(mat, scene, dir);
        albedo = tex ? glm::vec3(1.0f) : glm::vec3(0.82f, 0.82f, 0.85f);
        aiColor4D base(1.f, 1.f, 1.f, 1.f);
        if (mat->Get(AI_MATKEY_BASE_COLOR, base) == AI_SUCCESS) {
            albedo = {base.r, base.g, base.b};
        } else {
            aiColor3D color(1.f, 1.f, 1.f);
            if (mat->Get(AI_MATKEY_COLOR_DIFFUSE, color) == AI_SUCCESS) {
                albedo = {color.r, color.g, color.b};
            }
        }
        // Чёрный albedo вместе с текстурой сделал бы меш невидимым.
        if (tex && albedo.r + albedo.g + albedo.b < 0.001f) {
            albedo = glm::vec3(1.0f);
        }
    }
    return upload(vertices, indices, tex, albedo);
}

GLuint Model::load_material_texture(const aiMaterial* mat, const aiScene* scene, const std::string& dir) {
    // Поддерживаем одну текстуру на меш: сначала base color (glTF PBR),
    // затем diffuse (классические форматы).
    const aiTextureType types[] = {
        aiTextureType_BASE_COLOR,
        aiTextureType_DIFFUSE
    };
    for (aiTextureType type : types) {
        if (mat->GetTextureCount(type) == 0) continue;
        aiString str;
        if (mat->GetTexture(type, 0, &str) != AI_SUCCESS) continue;
        if (str.length == 0) continue;
        if (GLuint tex = resolve_texture(scene, dir, str.C_Str())) {
            return tex;
        }
    }
    return 0;
}

GLuint Model::resolve_texture(const aiScene* scene, const std::string& dir, const char* ref) {
    const std::string key = ref;
    auto cached = texture_cache.find(key);
    if (cached != texture_cache.end()) return cached->second;

    GLuint id = 0;
    // Ссылка вида "*0" — embedded-текстура GLB под индексом 0.
    const aiTexture* embedded = scene->GetEmbeddedTexture(ref);
    if (!embedded && !key.empty() && key[0] == '*') {
        const unsigned idx = static_cast<unsigned>(std::atoi(key.c_str() + 1));
        if (idx < scene->mNumTextures) embedded = scene->mTextures[idx];
    }
    if (embedded) {
        id = load_embedded_texture(embedded);
    } else {
        // Внешний файл: относительные пути разрешаем от папки модели.
        std::string full = key;
        if (!full.empty() && full[0] != '/') {
            full = dir + "/" + full;
        }
        id = load_texture_file(full);
    }
    if (id) {
        texture_cache.emplace(key, id);
        std::cout << "Текстура: " << key << std::endl;
    } else {
        std::cerr << "Не удалось загрузить текстуру: " << key << std::endl;
    }
    return id;
}