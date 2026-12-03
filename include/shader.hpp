#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <string>

inline constexpr const char* kVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aUv;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(transpose(inverse(uModel))) * aNormal;
    vUv = aUv;
    gl_Position = uProj * uView * world;
}
)";

inline constexpr const char* kFragmentShader = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;

out vec4 FragColor;

uniform vec3 uCamPos;
uniform vec3 uLightDir;
uniform vec3 uFillDir;
uniform float uFillIntensity;
uniform vec3 uAlbedo;
uniform sampler2D uTex;
uniform int uHasTex;
uniform int uUseLighting;

void main() {
    vec4 sampled = vec4(1.0);
    if (uHasTex == 1) {
        sampled = texture(uTex, vUv);
        if (sampled.a < 0.05) discard;
    }
    vec3 color = uAlbedo * sampled.rgb;
    if (uUseLighting == 1) {
        vec3 n = normalize(vNormal);
        vec3 l = normalize(-uLightDir);
        vec3 v = normalize(uCamPos - vWorldPos);
        vec3 h = normalize(l + v);
        float diff = max(dot(n, l), 0.0);
        float spec = pow(max(dot(n, h), 0.0), 48.0);
        vec3 ambient = 0.18 * color;
        float fill = max(dot(n, normalize(-uFillDir)), 0.0);
        color = ambient + color * diff + vec3(0.35) * spec + color * fill * uFillIntensity;
    }
    FragColor = vec4(color, 1.0);
}
)";

inline constexpr const char* kSolidVS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 uMVP;
void main() { gl_Position = uMVP * vec4(aPos, 1.0); }
)";

inline constexpr const char* kSolidFS = R"(
#version 330 core
uniform vec4 uColor;
out vec4 FragColor;
void main() { FragColor = uColor; }
)";

inline constexpr const char* kTexturedVS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aUv;
uniform mat4 uMVP;
out vec2 vUv;
void main() { vUv = aUv; gl_Position = uMVP * vec4(aPos, 1.0); }
)";

inline constexpr const char* kTexturedFS = R"(
#version 330 core
in vec2 vUv;
uniform sampler2D uTex;
out vec4 FragColor;
void main() { FragColor = texture(uTex, vUv); }
)";

inline constexpr const char* kLineVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 uView;
uniform mat4 uProj;
void main() {
    gl_Position = uProj * uView * vec4(aPos, 1.0);
}
)";

inline constexpr const char* kLineFragmentShader = R"(
#version 330 core
out vec4 FragColor;
uniform vec3 uColor;
void main() {
    FragColor = vec4(uColor, 1.0);
}
)";

class Shader {
public:
    GLuint id = 0;

    Shader() = default;
    Shader(const char* vs, const char* fs) { id = compile(vs, fs); }

    void use() const { glUseProgram(id); }

    void set_mat4(const char* name, const glm::mat4& m) const {
        glUniformMatrix4fv(glGetUniformLocation(id, name), 1, GL_FALSE, glm::value_ptr(m));
    }
    void set_vec3(const char* name, const glm::vec3& v) const {
        glUniform3fv(glGetUniformLocation(id, name), 1, glm::value_ptr(v));
    }
    void set_int(const char* name, int v) const {
        glUniform1i(glGetUniformLocation(id, name), v);
    }
    void set_float(const char* name, float v) const {
        glUniform1f(glGetUniformLocation(id, name), v);
    }

private:
    static GLuint compile(const char* vs_src, const char* fs_src) {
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
        glDeleteShader(vs);
        glDeleteShader(fs);
        return prog;
    }
};
