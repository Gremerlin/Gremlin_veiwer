#pragma once

// ---------------------------------------------------------------------------
// Исходники GLSL-шейдеров в виде строковых констант.
//
// Шейдер — программа, которая выполняется на видеокарте:
//   vertex (VS)   — для каждой вершины: куда её поставить на экране;
//   fragment (FS) — для каждого пикселя: какого он цвета.
//
// Держим их отдельным файлом, чтобы класс Shader (обёртка компиляции)
// не смешивался с текстами программ. Версия 330 core = OpenGL 3.3.
//
// Соглашение об uniform'ах: uModel/uView/uProj — матрицы модели, камеры,
// проекции; uTex — текстурный сэмплер; значения задаются из C++ каждый кадр.
// ---------------------------------------------------------------------------

// === Меш модели: key+fill свет, текстура, каркасный режим ===

inline constexpr const char* kVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aUv;
layout (location = 3) in ivec4 aBoneIds;
layout (location = 4) in vec4 aBoneWeights;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;
uniform int uSkinned;
// Палитра костей скинованного меша (128 = kMaxBones в scene_data.hpp).
uniform mat4 uBones[128];

void main() {
    vec4 local = vec4(aPos, 1.0);
    vec3 nrm = aNormal;
    if (uSkinned == 1) {
        // GPU-скиннинг: вершина = взвешенная сумма трансформаций костей.
        // Матрица кости уже содержит bind-offset и мировое положение нода.
        mat4 skin = aBoneWeights.x * uBones[aBoneIds.x]
                  + aBoneWeights.y * uBones[aBoneIds.y]
                  + aBoneWeights.z * uBones[aBoneIds.z]
                  + aBoneWeights.w * uBones[aBoneIds.w];
        local = skin * local;
        nrm = mat3(skin) * nrm;
    }
    vec4 world = uModel * local;
    vWorldPos = world.xyz;
    vNormal = mat3(transpose(inverse(uModel))) * nrm;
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
uniform float uAmbient;
uniform float uSpecular;
uniform float uShininess;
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
        float spec = pow(max(dot(n, h), 0.0), uShininess);
        vec3 ambient = uAmbient * color;
        float fill = max(dot(n, normalize(-uFillDir)), 0.0);
        color = ambient + color * diff + vec3(uSpecular) * spec + color * fill * uFillIntensity;
    }
    FragColor = vec4(color, 1.0);
}
)";

// === UI: сплошной цвет (панель, грани гизмо) ===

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

// === UI: текстура (подписи шрифтом font5x7) ===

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

// === Линии (сетка, рёбра гизмо) ===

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