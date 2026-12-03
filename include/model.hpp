#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <string>
#include <unordered_map>
#include <vector>

// Типы Assimp объявляем заранее (forward declaration): в заголовке нужны
// только указатели на них, полные определения подключаются в model.cpp.
struct aiScene;
struct aiNode;
struct aiMesh;
struct aiMaterial;

// ---------------------------------------------------------------------------
// Vertex — одна вершина меша: позиция, нормаль (для света), UV (для текстуры).
// Формат памяти должен совпадать с layout(location=...) в вершинном шейдере.
// ---------------------------------------------------------------------------
struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

// ---------------------------------------------------------------------------
// Mesh — один материал = один меш: геометрия в видеопамяти (VAO/VBO/EBO)
// + текстура + базовый цвет (albedo). Модель состоит из списка мешей.
// ---------------------------------------------------------------------------
struct Mesh {
    GLuint vao = 0;             // Vertex Array Object: формат вершин
    GLuint vbo = 0;             // Vertex Buffer Object: вершины
    GLuint ebo = 0;             // Element Buffer Object: индексы треугольников
    GLsizei index_count = 0;    // сколько индексов рисовать
    GLuint texture = 0;         // текстура базового цвета (0 = нет)
    glm::vec3 albedo{0.82f, 0.82f, 0.85f};  // базовый цвет без текстуры
    bool has_texture = false;

    // Отрисовка треугольников меша (шейдер настраивает вызывающая сторона).
    void draw() const;

    // Освободить GL-буферы. Текстура принадлежит Model (texture_cache).
    void destroy();
};

// Конвенция осей: вьюпорт Z-up (как Blender), glTF и большинство DCC — Y-up.
// to_blender переводит точку/направление из Y-up в Z-up: (x, y, z) → (x, −z, y).
// Применяется ПОСЛЕ нодовых трансформаций (поворот осей Blender лежит в них).
inline glm::vec3 to_blender(const glm::vec3& p) {
    return {p.x, -p.z, p.y};
}

// ---------------------------------------------------------------------------
// Model — загруженная 3D-модель: список мешей, кэш текстур, габаритный ящик
// (AABB — axis-aligned bounding box, минимальный параллелепипед по осям).
//
// Импорт выполняет Assimp (OBJ/glTF/FBX/STL/PLY/COLLADA). Ключевые тонкости,
// проверенные тестами (tests/uv_probe.cpp, render_test, orientation_test):
//  - UV нормализованы к OpenGL (v=0 снизу) → текстуры грузим перевёрнутыми;
//  - вершины мешей в локальном пространстве, поворот осей Blender (−90°X)
//    лежит в корне дерева нодов → нодовые трансформации накапливаются.
// ---------------------------------------------------------------------------
class Model {
public:
    std::vector<Mesh> meshes;
    std::unordered_map<std::string, GLuint> texture_cache;  // ссылка → GL-текстура
    glm::vec3 aabb_min{0.0f};
    glm::vec3 aabb_max{0.0f};
    std::string path;  // путь к файлу или имя процедурной модели

    bool empty() const { return meshes.empty(); }

    // Освободить все меши и текстуры, сбросить состояние.
    void clear();

    // Загрузить модель с диска. false = ошибка (сообщение в stderr).
    // Камеру и сетку НЕ трогает — это правило просмотрщика.
    bool load(const std::string& file);

    // Отрисовать все меши (шейдер настраивает Renderer).
    void draw() const;

    // Создать GL-буферы из вершин/индексов и вернуть Mesh.
    // Публичный: им пользуется и импорт, и процедурная геометрия (goblin.cpp).
    static Mesh upload(const std::vector<Vertex>& vertices,
                       const std::vector<unsigned>& indices,
                       GLuint texture,
                       const glm::vec3& albedo);

private:
    // Рекурсивный обход дерева нодов с накоплением трансформаций.
    void process_node(const aiNode* node, const aiScene* scene, const std::string& dir,
                      const glm::mat4& parent);

    // Конвертация одного меша Assimp: трансформация вершин/нормалей, to_blender,
    // UV, материал и текстура; попутно расширяется AABB модели.
    Mesh process_mesh(const aiMesh* mesh, const aiScene* scene, const std::string& dir,
                      const glm::mat4& transform);

    // Найти текстуру базового цвета материала (base color или diffuse).
    GLuint load_material_texture(const aiMaterial* mat, const aiScene* scene, const std::string& dir);

    // Разрешить ссылку на текстуру: embedded (GLB) или файл рядом с моделью.
    // Результат кэшируется по строке ссылки.
    GLuint resolve_texture(const aiScene* scene, const std::string& dir, const char* ref);
};