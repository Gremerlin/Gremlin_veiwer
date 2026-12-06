#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "scene_view.hpp"
#include "shader.hpp"

#include <string>
#include <vector>

class Model;
struct Settings;

// ---------------------------------------------------------------------------
// build_uv_lines — ЧИСТАЯ CPU-функция (без GL): классификация UV-треугольников
// меша и генерация рёбер для сцены развёртки.
//
// Каждый треугольник (тройка индексов) даёт 3 ребра = 6 вершин vec3(u, v, 0).
// Ребро попадает в одну из трёх групп (приоритет сверху вниз):
//   out     — любой UV треугольника вне квадрата [0,1] (текстура «уехала»);
//   flipped — вывернутый (обход противоположен доминирующему в модели) или
//             вырожденный (нулевая площадь) треугольник;
//   normal  — остальные.
//
// ПОЧЕМУ ОТНОСИТЕЛЬНЫЙ ДЕТЕКТОР, а не «площадь ≤ 0»: знаковая площадь UV
// зависит от конвенции формата. Assimp переворачивает V у glTF (v → 1−v),
// что зеркалит обход ВСЕХ треугольников — абсолютное правило «≤ 0» пометило
// бы вывернутыми целые glTF-модели (а FBX/OBJ без переворота — наоборот).
// Поэтому сначала определяется доминирующий обход модели (по суммарной
// абсолютной площади), и вывернутыми считаются треугольники с противоположным
// обходом — это ловит реальные вывернутые острова без ложных срабатываний.
// Индексы вне диапазона uv пропускаются (защита от битых данных).
// Вынесена отдельно, чтобы детектор проблем тестировался без окна и GL.
// ---------------------------------------------------------------------------
void build_uv_lines(const std::vector<glm::vec2>& uv,
                    const std::vector<unsigned>& indices,
                    std::vector<glm::vec3>& normal,
                    std::vector<glm::vec3>& out,
                    std::vector<glm::vec3>& flipped);

// ---------------------------------------------------------------------------
// UvView — СЦЕНА UV-развёртки (реализация ISceneView). Проверка целостности
// развёртки и текстур: видно разрывы/наложения/перевороты UV и вывернутые
// острова (задача инспектора экспорта, ROADMAP §3).
//
// Показывает развёртку ОДНОГО меша за раз (модель может состоять из многих):
//   фон   — текстура меша на квадрате [0,1]² (текстурированный шейдер);
//   сетка — рёбра UV-треугольников поверх (линейный шейдер, орто-проекция);
//   проблемы — рёбра вне [0,1] красным, вывернутые/вырожденные оранжевым.
//
// Свои инструменты (сцена владеет ими, ядро только передаёт ввод):
//   Tab / Shift+Tab — следующий/предыдущий меш (циклически);
//   колесо          — зум к курсору;
//   СКМ / ПКМ       — панорама (grab-стиль, содержимое следует за мышью);
//   F               — вписать/сброс вида (квадрат [0,1] по центру окна).
// Панель UI и гизмо здесь не рисуются — это инструменты 3D-сцены (ModelView).
//
// Ссылается на общие данные ядра ТОЛЬКО ДЛЯ ЧТЕНИЯ: const Model& (меши/ноды)
// и const Settings& (цвета/фон/процент заполнения из секции [uv]). Сцена-
// зритель: компилятор запрещает ей менять документ (данные принадлежат ядру).
// Если когда-нибудь появится правка развёртки, сцена станет редактором: const
// снимается осознанно, а запись идёт через узкие пишущие методы Model
// (синхронизирующие CPU-копию uv и GPU-буфер), а не прямой доступ к полям.
// Вид (зум/пан) сохраняется между переключениями сцен; при смене модели
// буферы перестраиваются.
// ---------------------------------------------------------------------------
class UvView : public ISceneView {
public:
    // model/settings — общие данные ядра, только чтение (сцена-зритель).
    UvView(const Model& model, const Settings& settings);

    void init(int fb_w, int fb_h) override;
    void destroy() override;
    void on_enter() override;
    void on_exit() override;
    void on_model_loaded() override;
    void draw(int fb_w, int fb_h) override;
    void on_key(int key, int action, int mods) override;
    void on_cursor(double x, double y, int fb_w, int fb_h) override;
    void on_mouse_button(int button, int action, int mods,
                         double x, double y, int fb_w, int fb_h) override;
    void on_scroll(double yoff, double x, double y, int fb_w, int fb_h) override;
    std::string title() const override;

private:
    // Один меш в видеопамяти: три группы рёбер (normal/out/flipped) + текстура.
    struct UvMesh {
        GLuint vao[3] = {0, 0, 0};
        GLuint vbo[3] = {0, 0, 0};
        GLsizei count[3] = {0, 0, 0};   // число вершин-концов рёбер в группе
        GLuint texture = 0;
        bool has_texture = false;
    };

    void rebuild(const Model& model);   // построить буферы всех мешей из Model
    void clear_meshes();                // освободить буферы мешей
    void reset_view();                  // zoom=1, центр (0.5,0.5)
    void switch_mesh(int dir);          // +1 следующий / −1 предыдущий (цикл)
    std::string mesh_name(int i) const; // имя нода меша или «меш N»
    // Орто-проекция UV→экран: квадрат [0,1] вписан по ограничивающей стороне
    // с процентом заполнения, центр вида center_, масштаб zoom_.
    glm::mat4 projection(int fb_w, int fb_h) const;
    float scale(int fb_w, int fb_h) const;  // пикселей на единицу UV

    // Общие данные ядра (ссылки только для чтения, не владеет).
    const Model& model_;
    const Settings& settings_;

    Shader line_shader_;   // рёбра UV (kLineVertexShader/kLineFragmentShader)
    Shader tex_shader_;    // фон-текстура (kTexturedVS/kTexturedFS)
    GLuint quad_vao_ = 0, quad_vbo_ = 0;   // unit-quad [0,1]² (pos+uv) для фона

    std::vector<UvMesh> meshes_;
    int current_ = 0;        // индекс показываемого меша
    bool built_ = false;     // буферы построены
    bool dirty_ = true;      // модель сменилась — перестроить при входе

    // Вид: центр в UV-координатах и масштаб (1 = квадрат [0,1] вписан в окно).
    glm::vec2 center_{0.5f, 0.5f};
    float zoom_ = 1.0f;

    // Состояние ввода: панорама СКМ/ПКМ.
    bool panning_ = false;
    double last_x_ = 0.0, last_y_ = 0.0;
};
