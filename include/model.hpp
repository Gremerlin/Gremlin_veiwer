#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "animation.hpp"
#include "scene_data.hpp"

#include <cstddef>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Mesh — один меш в видеопамяти (VAO/VBO/EBO) + текстура + базовый цвет.
//
// Вершины лежат в ЛОКАЛЬНОМ пространстве нода (bind-поза): мировое положение
// задаётся матрицей нода (node → Model::node_globals) при отрисовке, а для
// скинованных мешей — палитрой костей (bone_palette). Это позволяет анимировать
// модель, не перезаписывая вершины. Процедурная геометрия (гоблин) грузится
// сразу в мировых координатах: node = −1, матрица = единичная.
// ---------------------------------------------------------------------------
struct Mesh {
    GLuint vao = 0;             // Vertex Array Object: формат вершин
    GLuint vbo = 0;             // Vertex Buffer Object: вершины
    GLuint ebo = 0;             // Element Buffer Object: индексы треугольников
    GLsizei index_count = 0;    // сколько индексов рисовать
    GLuint texture = 0;         // текстура базового цвета (0 = нет)
    glm::vec3 albedo{0.82f, 0.82f, 0.85f};  // базовый цвет без текстуры
    bool has_texture = false;

    int node = -1;              // индекс нода в Model::nodes (−1 = мировые координаты)
    bool skinned = false;       // true: вершины деформируются палитрой костей
    std::vector<SceneBone> bones;         // кости этого меша (связь нод ↔ offset)
    std::vector<glm::mat4> bone_palette;  // ТЕКУЩИЕ матрицы скиннинга (каждый кадр)

    // CPU-копия UV и индексов для сцены UV-развёртки (U): вершины уходят в GPU
    // и исходные данные не сохраняются, а развёртке нужны UV треугольников на
    // CPU (построение рёбер + детектор проблем). Лёгкая копия: 8 байт/вершину
    // + 4 байта/индекс. Заполняется в Model::upload, очищается в destroy.
    std::vector<glm::vec2> uv;
    std::vector<unsigned> indices;

    // Отрисовка треугольников меша (шейдер настраивает вызывающая сторона).
    void draw() const;

    // Освободить GL-буферы. Текстура принадлежит Model.
    void destroy();
};

// ---------------------------------------------------------------------------
// ModelStats — счётчики модели для оверлея статистики (клавиша I / кнопка
// панели). Объекты — GL-меши (одна ссылка «нод → меш» = один объект),
// текстуры — успешно загруженные GL-текстуры.
// ---------------------------------------------------------------------------
struct ModelStats {
    std::size_t triangles = 0;
    std::size_t objects = 0;
    std::size_t textures = 0;
};

// ---------------------------------------------------------------------------
// Model — загруженная 3D-модель: меши в видеопамяти, дерево нодов, клипы
// анимаций, габаритный ящик (AABB).
//
// Импорт отделён от ядра интерфейсом IModelLoader (model_loader.hpp):
// load() получает нейтральный SceneData от загрузчика (сейчас AssimpLoader)
// и строит из него GL-ресурсы. О форматах файлов и Assimp ядро не знает.
//
// Конвенции (контракт SceneData, проверяется тестами): мир Z-up, UV v=0
// снизу, вершины в локальном пространстве, время анимаций в секундах.
// Сам Model камеру/сетку не трогает; вписывание после загрузки делает 3D-сцена.
// ---------------------------------------------------------------------------
class Model {
public:
    std::vector<Mesh> meshes;
    std::vector<GLuint> textures_gl;      // GL-текстуры по индексам SceneData::textures
    glm::vec3 aabb_min{0.0f};
    glm::vec3 aabb_max{0.0f};
    std::string path;                     // путь к файлу или имя процедурной модели

    // Дерево нодов и анимации — нейтральные данные из SceneData.
    std::vector<SceneNode> nodes;
    int root = 0;
    std::vector<SceneAnimation> clips;    // анимационные клипы модели
    std::vector<glm::mat4> node_globals;  // ТЕКУЩИЕ глобальные матрицы нодов
    AnimationPlayer player;               // состояние проигрывания (время, play/pause)

    bool empty() const { return meshes.empty(); }

    // Счётчики для оверлея статистики (панель читает их каждый кадр).
    ModelStats stats() const;

    // Освободить все меши и текстуры, сбросить состояние.
    void clear();

    // Загрузить модель с диска через IModelLoader. false = ошибка (stderr).
    bool load(const std::string& file);

    // Построить GL-ресурсы из нейтрального представления (после загрузки).
    bool build_from_scene(SceneData&& scene);

    // Пересчитать глобальные матрицы нодов и палитры костей для ТЕКУЩЕЙ позы.
    // Вызывается каждый кадр после шага анимации (и один раз при загрузке).
    void update_pose();

    // Матрица модели для меша: скинованный → единичная (всё в палитре),
    // иначе глобальная матрица его нода (или единичная для процедурных).
    glm::mat4 mesh_transform(const Mesh& mesh) const;

    // Отрисовать все меши (шейдер настраивает Renderer).
    void draw() const;

    // Создать GL-буферы из вершин/индексов и вернуть Mesh.
    // Публичный: им пользуется и импорт, и процедурная геометрия (goblin.cpp).
    static Mesh upload(const std::vector<Vertex>& vertices,
                       const std::vector<unsigned>& indices,
                       GLuint texture,
                       const glm::vec3& albedo);
};
