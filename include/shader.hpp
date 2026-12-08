#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

// ---------------------------------------------------------------------------
// Shader — обёртка над шейдерной программой OpenGL.
//
// Жизненный цикл: конструктор компилирует VS+FS и линкует их в программу,
// use() делает её активной, set_*() передают значения uniform-переменных.
// Ошибки компиляции/линковки выводятся в stderr (программа не падает).
//
// Тексты шейдеров лежат отдельно — в shader_sources.hpp.
// ---------------------------------------------------------------------------
class Shader {
public:
    GLuint id = 0;  // GL-идентификатор программы; 0 = не создана

    Shader() = default;
    Shader(const char* vs, const char* fs);

    // Сделать программу активной для последующих вызовов отрисовки.
    void use() const;

    // Передать uniform-переменные (имя должно совпадать с объявлением в GLSL).
    void set_mat4(const char* name, const glm::mat4& m) const;
    // Массив матриц (например, палитра костей "uBones[0]"): count элементов.
    void set_mat4_array(const char* name, const glm::mat4* m, int count) const;
    void set_vec3(const char* name, const glm::vec3& v) const;
    void set_vec2(const char* name, const glm::vec2& v) const;
    void set_int(const char* name, int v) const;
    void set_float(const char* name, float v) const;

private:
    // Компиляция двух шейдеров и линковка в программу; возвращает id.
    static GLuint compile(const char* vs_src, const char* fs_src);
};