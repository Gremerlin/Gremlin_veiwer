#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "camera.hpp"
#include "shader.hpp"

// ---------------------------------------------------------------------------
// ViewGizmo — навигационный куб в правом верхнем углу, как в Blender.
//
// Полупрозрачный куб с цветными подписями осей (X красный, Y зелёный,
// Z синий; отрицательные оси темнее). Куб всегда повёрнут так же, как вид
// сцены: это «компас» камеры.
//
// Взаимодействие:
//   клик по грани  → плавный снап камеры к соответствующему виду;
//   drag по кубу   → свободное вращение вида (сцена следует за мышью).
// Проекция куба перспективная и использует тот же объектив (фокусное
// расстояние), что и вьюпорт — поэтому искажения совпадают.
//
// Гизмо остаётся кастомным даже при переходе на GUI-библиотеку:
// 3D-навигационного куба в ImGui и подобных нет.
// ---------------------------------------------------------------------------
class ViewGizmo {
public:
    // Индексы граней: 0:+X 1:−X 2:+Y 3:−Y 4:+Z 5:−Z
    static constexpr int kFaceCount = 6;

    // Создать GL-ресурсы: геометрия куба/рёбер/подписей, текстуры, шейдеры.
    void init();

    // Освободить GL-ресурсы.
    void destroy();

    // Геометрия региона на экране (значения по умолчанию = как в Blender-стиле):
    // max_size — сторона квадрата, margin — отступ справа, top_margin — сверху
    // (под панелью ползунков). Вызывается со значениями из конфига.
    void configure(int max_size, int margin, int top_margin);

    // Подсветка грани под курсором (−1 = нет).
    void set_hover(int face);
    int hover() const;

    // Отрисовка в своём регионе (scissor + viewport), поверх сцены.
    void draw(const OrbitCamera& cam, int fb_w, int fb_h, float focal_mm);

    // Пикинг: грань под курсором (координаты GLFW, y вниз) или −1.
    // Луч из камеры через курсор пересекается с кубом [−1,1]³ (slab-тест).
    int pick(double mx, double my, const OrbitCamera& cam, int fb_w, int fb_h, float focal_mm) const;

    // Целевые углы камеры для вида по грани (как в Blender: −Y = спереди,
    // +Z = сверху). Top/Bottom выравниваются по осям: yaw=−90 даёт X вправо,
    // Y вверх на экране для Top и Y вниз для Bottom.
    static void view_angles(int face, float& yaw, float& pitch);

private:
    struct LabelVert { glm::vec3 pos; glm::vec2 uv; };

    static constexpr float kExtent = 1.75f;  // «размер» куба для подбора дистанции

    // Тот же объектив, что и во вьюпорте: сенсор 36 мм, квадратный регион.
    // fov — угол обзора, dist — дистанция камеры куба (защита от входа внутрь).
    static void lens(float focal_mm, float& fov, float& dist);

    // Квадрат региона гизмо в пикселях фреймбуфера (y вверх, как в GL).
    void region(int fb_w, int fb_h, int& size, int& x0, int& y0) const;

    GLuint cube_vao_ = 0, cube_vbo_ = 0, cube_ebo_ = 0;
    GLuint label_vao_ = 0, label_vbo_ = 0;
    GLuint edge_vao_ = 0, edge_vbo_ = 0;
    GLuint label_tex_[kFaceCount] = {};
    Shader solid_;   // грани и рёбра (сплошной цвет)
    Shader label_;   // подписи осей (текстуры font5x7)
    int hover_ = -1;
    int max_size_ = 110;    // значения по умолчанию; configure() меняет их
    int margin_ = 12;
    int top_margin_ = 48;
};