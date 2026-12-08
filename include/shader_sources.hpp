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

// === SSAO (режим «Без света + AO»): G-буфер → окклюзия → размытие → композит ===

// G-буфер: альбедо + view-нормали в два цветовых аттачмента (MRT).
// Вершинный шейдер — общий kVertexShader (скиннинг работает без дублирования).
inline constexpr const char* kGBufferFS = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;

layout (location = 0) out vec4 gAlbedo;
layout (location = 1) out vec4 gNormal;

uniform mat4 uView;
uniform vec3 uAlbedo;
uniform sampler2D uTex;
uniform int uHasTex;

void main() {
    vec4 sampled = vec4(1.0);
    if (uHasTex == 1) {
        sampled = texture(uTex, vUv);
        // Вырезы текстуры не должны давать AO-призраков.
        if (sampled.a < 0.05) discard;
    }
    gAlbedo = vec4(uAlbedo * sampled.rgb, 1.0);
    // view — жёсткое преобразование (lookAt), mat3(uView) корректна для нормалей.
    gNormal = vec4(normalize(mat3(uView) * vNormal), 1.0);
}
)";

// Полноэкранный треугольник по gl_VertexID (без буферов; нужен пустой VAO).
inline constexpr const char* kFullscreenVS = R"(
#version 330 core
out vec2 vUv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Экранная окклюзия: полусферные выборки вокруг view-позиции пикселя,
// позиция восстанавливается из глубины обратной проекцией.
inline constexpr const char* kSsaoFS = R"(
#version 330 core
in vec2 vUv;
out float FragColor;

uniform sampler2D uDepth;
uniform sampler2D uNormal;
uniform sampler2D uNoise;
uniform mat4 uProj;
uniform mat4 uInvProj;
uniform vec3 uKernel[64];
uniform vec2 uNoiseScale;   // (fb_w/4, fb_h/4) — тайл шума 4x4
uniform float uRadius;
uniform float uBias;
uniform int uSamples;

// Восстановление view-позиции из глубины (обратная проекция).
vec3 view_pos(vec2 uv, float d) {
    vec4 clip = vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    vec4 v = uInvProj * clip;
    return v.xyz / v.w;
}

void main() {
    float d = texture(uDepth, vUv).r;
    if (d >= 1.0) { FragColor = 1.0; return; }   // фон не затеняем
    vec3 pos = view_pos(vUv, d);
    vec3 n = normalize(texture(uNormal, vUv).xyz);
    vec3 rv = normalize(texture(uNoise, vUv * uNoiseScale).xyz);
    // Базис TBN: случайный вектор шума вращает полусферу вокруг нормали.
    vec3 t = normalize(rv - n * dot(rv, n));
    mat3 TBN = mat3(t, cross(n, t), n);
    float occ = 0.0;
    for (int i = 0; i < uSamples; ++i) {
        vec3 sp = pos + TBN * uKernel[i] * uRadius;
        vec4 off = uProj * vec4(sp, 1.0);
        off.xy = off.xy / off.w * 0.5 + 0.5;
        float sd = view_pos(off.xy, texture(uDepth, off.xy).r).z;
        // View смотрит вдоль -Z: выборка закрыта, если поверхность ближе к камере.
        float range = smoothstep(0.0, 1.0, uRadius / abs(pos.z - sd));
        occ += (sd >= sp.z + uBias ? 1.0 : 0.0) * range;
    }
    FragColor = 1.0 - occ / float(uSamples);
}
)";

// Размытие AO box-фильтром 4x4 — под тайл шума, убирает его рисунок.
inline constexpr const char* kBlurFS = R"(
#version 330 core
in vec2 vUv;
out float FragColor;
uniform sampler2D uAo;
uniform vec2 uTexel;   // (1/fb_w, 1/fb_h)
void main() {
    float sum = 0.0;
    for (int x = -2; x < 2; ++x)
        for (int y = -2; y < 2; ++y)
            sum += texture(uAo, vUv + vec2(float(x), float(y)) * uTexel).r;
    FragColor = sum / 16.0;
}
)";

// Композит: альбедо × AO в целевой буфер + восстановление глубины сцены,
// чтобы сетка/гизмо, рисуемые после, корректно отсекались моделью.
inline constexpr const char* kCompositeFS = R"(
#version 330 core
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uAlbedo;
uniform sampler2D uAo;
uniform sampler2D uDepth;
uniform float uIntensity;
void main() {
    float ao = mix(1.0, texture(uAo, vUv).r, uIntensity);
    FragColor = vec4(texture(uAlbedo, vUv).rgb * ao, 1.0);
    gl_FragDepth = texture(uDepth, vUv).r;
}
)";