#include "shader.hpp"

#include <glm/gtc/type_ptr.hpp>  // glm::value_ptr — указатель на данные матрицы/вектора
#include <iostream>

Shader::Shader(const char* vs, const char* fs) {
    id = compile(vs, fs);
}

void Shader::use() const {
    glUseProgram(id);
}

void Shader::set_mat4(const char* name, const glm::mat4& m) const {
    glUniformMatrix4fv(glGetUniformLocation(id, name), 1, GL_FALSE, glm::value_ptr(m));
}

void Shader::set_mat4_array(const char* name, const glm::mat4* m, int count) const {
    if (count <= 0) return;
    glUniformMatrix4fv(glGetUniformLocation(id, name), count, GL_FALSE, glm::value_ptr(m[0]));
}

void Shader::set_vec3(const char* name, const glm::vec3& v) const {
    glUniform3fv(glGetUniformLocation(id, name), 1, glm::value_ptr(v));
}

void Shader::set_vec2(const char* name, const glm::vec2& v) const {
    glUniform2fv(glGetUniformLocation(id, name), 1, glm::value_ptr(v));
}

void Shader::set_int(const char* name, int v) const {
    glUniform1i(glGetUniformLocation(id, name), v);
}

void Shader::set_float(const char* name, float v) const {
    glUniform1f(glGetUniformLocation(id, name), v);
}

GLuint Shader::compile(const char* vs_src, const char* fs_src) {
    // Компилируем один шейдер; при ошибке печатаем лог видеокарты.
    auto compile_one = [](GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::cerr << "Shader compile error:\n" << log << std::endl;
        }
        return s;
    };
    GLuint vs = compile_one(GL_VERTEX_SHADER, vs_src);
    GLuint fs = compile_one(GL_FRAGMENT_SHADER, fs_src);

    // Линкуем VS+FS в единую программу — она и выполняется на GPU.
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        std::cerr << "Shader link error:\n" << log << std::endl;
    }
    // Отдельные шейдеры больше не нужны — программа хранит результат линковки.
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}