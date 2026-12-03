#pragma once

#include <glad/glad.h>

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

struct Mesh {
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;
    GLsizei index_count = 0;
    GLuint texture = 0;
    glm::vec3 albedo{0.82f, 0.82f, 0.85f};
    bool has_texture = false;

    void draw() const {
        if (has_texture) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, texture);
        }
        glBindVertexArray(vao);
        glDrawElements(GL_TRIANGLES, index_count, GL_UNSIGNED_INT, nullptr);
        glBindVertexArray(0);
    }

    void destroy() {
        if (ebo) glDeleteBuffers(1, &ebo);
        if (vbo) glDeleteBuffers(1, &vbo);
        if (vao) glDeleteVertexArrays(1, &vao);
        vao = vbo = ebo = 0;
        texture = 0;
        has_texture = false;
    }
};

inline GLuint upload_rgba_texture(int w, int h, int n, const unsigned char* data) {
    GLenum format = GL_RGB;
    if (n == 1) format = GL_RED;
    else if (n == 3) format = GL_RGB;
    else if (n == 4) format = GL_RGBA;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return tex;
}

// Вьюпорт в Z-up (как Blender); glTF и большинство DCC-экспортов — Y-up.
inline glm::vec3 to_blender(const glm::vec3& p) {
    return {p.x, -p.z, p.y};
}

inline glm::mat4 to_glm(const aiMatrix4x4& m) {
    return glm::mat4(m.a1, m.b1, m.c1, m.d1,
                     m.a2, m.b2, m.c2, m.d2,
                     m.a3, m.b3, m.c3, m.d3,
                     m.a4, m.b4, m.c4, m.d4);
}

// Assimp приводит UV всех форматов (включая glTF) к OpenGL-конвенции:
// v=0 — нижний край изображения, поэтому картинку грузим перевёрнутой.
inline GLuint load_texture_file(const std::string& path) {
    stbi_set_flip_vertically_on_load(1);
    int w = 0, h = 0, n = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 0);
    if (!data) return 0;
    GLuint tex = upload_rgba_texture(w, h, n, data);
    stbi_image_free(data);
    return tex;
}

inline GLuint load_texture_memory(const unsigned char* data, int size) {
    stbi_set_flip_vertically_on_load(1);
    int w = 0, h = 0, n = 0;
    unsigned char* pixels = stbi_load_from_memory(data, size, &w, &h, &n, 0);
    if (!pixels) return 0;
    GLuint tex = upload_rgba_texture(w, h, n, pixels);
    stbi_image_free(pixels);
    return tex;
}

inline GLuint load_embedded_texture(const aiTexture* tex) {
    if (!tex) return 0;
    if (tex->mHeight == 0) {
        return load_texture_memory(reinterpret_cast<const unsigned char*>(tex->pcData),
                                   static_cast<int>(tex->mWidth));
    }
    std::vector<unsigned char> rgba(static_cast<size_t>(tex->mWidth) * tex->mHeight * 4);
    for (unsigned y = 0; y < tex->mHeight; ++y) {
        const unsigned src_y = tex->mHeight - 1 - y;
        for (unsigned x = 0; x < tex->mWidth; ++x) {
            const aiTexel& t = tex->pcData[src_y * tex->mWidth + x];
            const size_t dst = (static_cast<size_t>(y) * tex->mWidth + x) * 4;
            rgba[dst + 0] = t.r;
            rgba[dst + 1] = t.g;
            rgba[dst + 2] = t.b;
            rgba[dst + 3] = t.a;
        }
    }
    return upload_rgba_texture(static_cast<int>(tex->mWidth), static_cast<int>(tex->mHeight), 4, rgba.data());
}

// Процедурная голова гоблина (дефолтная модель): мир Z-up, лицо смотрит в −Y.
namespace goblin_detail {

constexpr float kPi = 3.14159265358979f;

inline float sstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void smooth_normals(std::vector<Vertex>& v, const std::vector<unsigned>& idx) {
    for (auto& vert : v) vert.normal = glm::vec3(0.0f);
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const glm::vec3& p0 = v[idx[i]].position;
        const glm::vec3& p1 = v[idx[i + 1]].position;
        const glm::vec3& p2 = v[idx[i + 2]].position;
        const glm::vec3 n = glm::cross(p1 - p0, p2 - p0);
        v[idx[i]].normal += n;
        v[idx[i + 1]].normal += n;
        v[idx[i + 2]].normal += n;
    }
    for (auto& vert : v) {
        const float len = glm::length(vert.normal);
        vert.normal = len > 1e-8f ? vert.normal / len : glm::vec3(0.0f, 0.0f, 1.0f);
    }
}

inline std::vector<glm::vec3> bezier(const glm::vec3& p0, const glm::vec3& p1,
                                     const glm::vec3& p2, int n) {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= n; ++i) {
        const float t = static_cast<float>(i) / n, s = 1.0f - t;
        pts.push_back(s * s * p0 + 2.0f * s * t * p1 + t * t * p2);
    }
    return pts;
}

inline std::vector<glm::vec3> bezier3(const glm::vec3& p0, const glm::vec3& p1,
                                      const glm::vec3& p2, const glm::vec3& p3, int n) {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= n; ++i) {
        const float t = static_cast<float>(i) / n, s = 1.0f - t;
        pts.push_back(s * s * s * p0 + 3.0f * s * s * t * p1 + 3.0f * s * t * t * p2 + t * t * t * p3);
    }
    return pts;
}

template <class Deform>
inline void ellipsoid(std::vector<Vertex>& v, std::vector<unsigned>& idx,
                      const glm::vec3& center, const glm::vec3& radii,
                      int stacks, int slices, Deform deform) {
    const unsigned base = static_cast<unsigned>(v.size());
    for (int iy = 0; iy <= stacks; ++iy) {
        const float phi = kPi * static_cast<float>(iy) / stacks;
        for (int ix = 0; ix <= slices; ++ix) {
            const float th = 2.0f * kPi * static_cast<float>(ix) / slices;
            const glm::vec3 d(std::sin(phi) * std::cos(th), std::sin(phi) * std::sin(th), std::cos(phi));
            v.push_back({center + deform(d * radii), {0.0f, 0.0f, 1.0f},
                         {static_cast<float>(ix) / slices, static_cast<float>(iy) / stacks}});
        }
    }
    for (int iy = 0; iy < stacks; ++iy) {
        for (int ix = 0; ix < slices; ++ix) {
            const unsigned a = base + iy * (slices + 1) + ix;
            const unsigned b = a + 1, c = a + slices + 2, d2 = a + slices + 1;
            idx.insert(idx.end(), {a, d2, c, a, c, b});
        }
    }
}

// Трубка/конус по пути: эллиптические кольца, ось «ширины» задаётся hint.
inline void tube(std::vector<Vertex>& v, std::vector<unsigned>& idx,
                 const std::vector<glm::vec3>& path,
                 const std::vector<float>& rmaj, const std::vector<float>& rmin,
                 const glm::vec3& hint, int radial) {
    const int n = static_cast<int>(path.size());
    const unsigned base = static_cast<unsigned>(v.size());
    std::vector<glm::vec3> S(n), B(n);
    for (int j = 0; j < n; ++j) {
        const glm::vec3 t = glm::normalize(path[std::min(j + 1, n - 1)] - path[std::max(j - 1, 0)]);
        glm::vec3 s = hint - t * glm::dot(hint, t);
        s = glm::length(s) > 1e-6f ? glm::normalize(s) : glm::vec3(1.0f, 0.0f, 0.0f);
        S[j] = s;
        B[j] = glm::cross(t, s);
    }
    for (int j = 0; j < n; ++j) {
        for (int k = 0; k < radial; ++k) {
            const float a = 2.0f * kPi * static_cast<float>(k) / radial;
            v.push_back({path[j] + S[j] * (rmaj[j] * std::cos(a)) + B[j] * (rmin[j] * std::sin(a)),
                         {0.0f, 0.0f, 1.0f},
                         {static_cast<float>(k) / radial, static_cast<float>(j) / (n - 1)}});
        }
    }
    for (int j = 0; j + 1 < n; ++j) {
        for (int k = 0; k < radial; ++k) {
            const unsigned a = base + j * radial + k;
            const unsigned b = base + j * radial + (k + 1) % radial;
            const unsigned c = base + (j + 1) * radial + (k + 1) % radial;
            const unsigned d2 = base + (j + 1) * radial + k;
            idx.insert(idx.end(), {a, b, c, a, c, d2});
        }
    }
    const unsigned c0 = static_cast<unsigned>(v.size());
    v.push_back({path.front(), {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}});
    v.push_back({path.back(), {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}});
    for (int k = 0; k < radial; ++k) {
        const unsigned a = base + k, b = base + (k + 1) % radial;
        idx.insert(idx.end(), {c0, b, a});
        const unsigned a2 = base + (n - 1) * radial + k, b2 = base + (n - 1) * radial + (k + 1) % radial;
        idx.insert(idx.end(), {c0 + 1, a2, b2});
    }
}

}  // namespace goblin_detail

class Model {
public:
    std::vector<Mesh> meshes;
    std::unordered_map<std::string, GLuint> texture_cache;
    glm::vec3 aabb_min{0.0f};
    glm::vec3 aabb_max{0.0f};
    std::string path;

    bool empty() const { return meshes.empty(); }

    void clear() {
        for (auto& m : meshes) m.destroy();
        meshes.clear();
        for (auto& kv : texture_cache) {
            if (kv.second) glDeleteTextures(1, &kv.second);
        }
        texture_cache.clear();
        path.clear();
    }

    bool load(const std::string& file) {
        Assimp::Importer importer;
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

    void load_goblin() {
        clear();
        path = "(goblin)";
        aabb_min = glm::vec3(std::numeric_limits<float>::max());
        aabb_max = glm::vec3(std::numeric_limits<float>::lowest());

        const glm::vec3 skin(0.45f, 0.60f, 0.32f);
        const glm::vec3 eye_color(0.93f, 0.89f, 0.60f);
        const glm::vec3 pupil_color(0.04f, 0.04f, 0.05f);
        const glm::vec3 brow_color(0.12f, 0.16f, 0.09f);
        const glm::vec3 mouth_color(0.10f, 0.08f, 0.08f);
        const glm::vec3 fang_color(0.92f, 0.90f, 0.82f);
        const auto identity = [](const glm::vec3& p) { return p; };

        auto finish = [&](std::vector<Vertex>& v, std::vector<unsigned>& idx, const glm::vec3& color) {
            goblin_detail::smooth_normals(v, idx);
            for (const auto& vert : v) {
                aabb_min = glm::min(aabb_min, vert.position);
                aabb_max = glm::max(aabb_max, vert.position);
            }
            meshes.push_back(upload(v, idx, 0, color));
        };

        // Череп: эллипсоид со скульптурой — надбровье, глазницы, скулы, челюсть.
        {
            std::vector<Vertex> v;
            std::vector<unsigned> idx;
            goblin_detail::ellipsoid(v, idx, {0.0f, 0.0f, 0.0f}, {0.95f, 1.0f, 1.02f}, 48, 64,
                [](const glm::vec3& p0) {
                    const auto sq = [](float x) { return x * x; };
                    const glm::vec3 d = glm::normalize(p0);
                    glm::vec3 p = p0;
                    if (p.y < 0.0f) p.y *= 0.88f;
                    const float t = std::clamp(-d.z, 0.0f, 1.0f);
                    const float jaw = 1.0f - 0.42f * std::pow(t, 1.5f);
                    p.x *= jaw;
                    p.y *= jaw;
                    p.y -= 0.10f * t * t;
                    const float front = std::max(0.0f, -d.y);
                    p.y -= 0.17f * std::exp(-sq((d.z - 0.30f) / 0.16f))
                                 * std::exp(-sq(d.x / 0.60f)) * front;
                    for (float sx : {-1.0f, 1.0f}) {
                        const glm::vec3 socket = glm::normalize(glm::vec3(0.45f * sx, -0.85f, 0.22f));
                        p -= d * 0.20f * goblin_detail::sstep(0.80f, 0.97f, glm::dot(d, socket));
                        const glm::vec3 cheek = glm::normalize(glm::vec3(0.70f * sx, -0.55f, -0.20f));
                        p += d * 0.07f * goblin_detail::sstep(0.86f, 0.99f, glm::dot(d, cheek));
                    }
                    const glm::vec3 muzzle = glm::normalize(glm::vec3(0.0f, -0.9f, -0.45f));
                    p.y -= 0.10f * goblin_detail::sstep(0.80f, 0.98f, glm::dot(d, muzzle));
                    return p;
                });
            finish(v, idx, skin);
        }

        // Нос: длинный острый конус по дуге, кончик слегка опущен.
        {
            std::vector<Vertex> v;
            std::vector<unsigned> idx;
            const auto pts = goblin_detail::bezier({0.0f, -0.70f, 0.10f}, {0.0f, -1.55f, -0.02f},
                                                   {0.0f, -2.15f, -0.42f}, 16);
            std::vector<float> rmaj, rmin;
            for (size_t i = 0; i < pts.size(); ++i) {
                const float t = static_cast<float>(i) / (pts.size() - 1);
                const float r = 0.26f * std::pow(1.0f - t, 0.9f) + 0.001f;
                rmaj.push_back(r);
                rmin.push_back(r);
            }
            goblin_detail::tube(v, idx, pts, rmaj, rmin, {0.0f, 0.0f, 1.0f}, 20);
            finish(v, idx, skin);
        }

        // Уши: большие острые «лопухи», плоские спереди-назад, торчат вверх-в стороны.
        for (float sx : {-1.0f, 1.0f}) {
            std::vector<Vertex> v;
            std::vector<unsigned> idx;
            const auto pts = goblin_detail::bezier({0.80f * sx, 0.05f, 0.15f}, {1.45f * sx, 0.20f, 0.42f},
                                                   {2.05f * sx, 0.30f, 0.85f}, 12);
            const glm::vec3 hint = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f),
                                                             pts.back() - pts.front()));
            std::vector<float> rmaj, rmin;
            for (size_t i = 0; i < pts.size(); ++i) {
                const float t = static_cast<float>(i) / (pts.size() - 1);
                rmaj.push_back(0.34f * std::pow(1.0f - t, 0.7f) + 0.001f);
                rmin.push_back(0.11f * std::pow(1.0f - t, 0.9f) + 0.001f);
            }
            goblin_detail::tube(v, idx, pts, rmaj, rmin, hint, 16);
            finish(v, idx, skin);
        }

        // Глаза в глазницах + вертикальные щелевидные зрачки.
        for (float sx : {-1.0f, 1.0f}) {
            std::vector<Vertex> v;
            std::vector<unsigned> idx;
            goblin_detail::ellipsoid(v, idx, {0.37f * sx, -0.55f, 0.24f}, {0.22f, 0.22f, 0.22f},
                                     20, 28, identity);
            finish(v, idx, eye_color);
            v.clear();
            idx.clear();
            goblin_detail::ellipsoid(v, idx, {0.37f * sx, -0.76f, 0.25f}, {0.045f, 0.07f, 0.12f},
                                     12, 16, identity);
            finish(v, idx, pupil_color);
        }

        // Брови: злые, внутренние концы опущены к переносице.
        for (float sx : {-1.0f, 1.0f}) {
            std::vector<Vertex> v;
            std::vector<unsigned> idx;
            const auto pts = goblin_detail::bezier({0.16f * sx, -0.84f, 0.46f}, {0.42f * sx, -0.68f, 0.56f},
                                                   {0.66f * sx, -0.44f, 0.62f}, 8);
            std::vector<float> r(pts.size(), 0.05f);
            goblin_detail::tube(v, idx, pts, r, r, {0.0f, 0.0f, 1.0f}, 8);
            finish(v, idx, brow_color);
        }

        // Рот: широкая ухмылка, уголки приподняты.
        {
            std::vector<Vertex> v;
            std::vector<unsigned> idx;
            const auto pts = goblin_detail::bezier3({-0.50f, -0.62f, -0.40f}, {-0.22f, -0.86f, -0.52f},
                                                    {0.22f, -0.86f, -0.52f}, {0.50f, -0.62f, -0.40f}, 16);
            std::vector<float> r;
            for (size_t i = 0; i < pts.size(); ++i) {
                const float t = static_cast<float>(i) / (pts.size() - 1);
                r.push_back(0.012f + 0.033f * std::sin(goblin_detail::kPi * t));
            }
            goblin_detail::tube(v, idx, pts, r, r, {0.0f, 0.0f, 1.0f}, 10);
            finish(v, idx, mouth_color);
        }

        // Клыки: два маленьких конуса вниз от верхней губы.
        for (float sx : {-1.0f, 1.0f}) {
            std::vector<Vertex> v;
            std::vector<unsigned> idx;
            const std::vector<glm::vec3> pts = {
                {0.28f * sx, -0.74f, -0.44f}, {0.29f * sx, -0.77f, -0.53f}, {0.29f * sx, -0.78f, -0.62f}
            };
            const std::vector<float> r = {0.045f, 0.025f, 0.001f};
            goblin_detail::tube(v, idx, pts, r, r, {0.0f, 1.0f, 0.0f}, 8);
            finish(v, idx, fang_color);
        }
    }

    void draw() const {
        for (const auto& m : meshes) m.draw();
    }

private:
    static Mesh upload(const std::vector<Vertex>& vertices,
                       const std::vector<unsigned>& indices,
                       GLuint texture,
                       const glm::vec3& albedo) {
        Mesh mesh;
        mesh.index_count = static_cast<GLsizei>(indices.size());
        mesh.texture = texture;
        mesh.has_texture = texture != 0;
        mesh.albedo = albedo;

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

    void process_node(const aiNode* node, const aiScene* scene, const std::string& dir,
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

    Mesh process_mesh(const aiMesh* mesh, const aiScene* scene, const std::string& dir,
                      const glm::mat4& transform) {
        std::vector<Vertex> vertices;
        std::vector<unsigned> indices;
        vertices.reserve(mesh->mNumVertices);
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
            if (tex && albedo.r + albedo.g + albedo.b < 0.001f) {
                albedo = glm::vec3(1.0f);
            }
        }
        return upload(vertices, indices, tex, albedo);
    }

    GLuint load_material_texture(const aiMaterial* mat, const aiScene* scene, const std::string& dir) {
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

    GLuint resolve_texture(const aiScene* scene, const std::string& dir, const char* ref) {
        const std::string key = ref;
        auto cached = texture_cache.find(key);
        if (cached != texture_cache.end()) return cached->second;

        GLuint id = 0;
        const aiTexture* embedded = scene->GetEmbeddedTexture(ref);
        if (!embedded && !key.empty() && key[0] == '*') {
            const unsigned idx = static_cast<unsigned>(std::atoi(key.c_str() + 1));
            if (idx < scene->mNumTextures) embedded = scene->mTextures[idx];
        }
        if (embedded) {
            id = load_embedded_texture(embedded);
        } else {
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
};
