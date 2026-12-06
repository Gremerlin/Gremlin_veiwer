// Тест сцены UV-развёртки (UvView) и детектора проблем UV.
//  1) CPU (без GL): build_uv_lines классифицирует треугольники — normal/out/
//     flipped, приоритет «вне [0,1]», вырожденные (площадь 0) → flipped.
//  2) GL (offscreen): test_quad.glb — фон-текстура (верх красный/низ синий)
//     + сетка UV присутствует; фон вне квадрата — цвет из Settings.
//  3) GL: меш с «плохими» UV — рёбра вне [0,1] красным, вывернутые оранжевым.
//  4) static_assert: ModelView и UvView — наследники ISceneView (шов сцен).
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "model.hpp"
#include "model_view.hpp"
#include "scene_view.hpp"
#include "settings.hpp"
#include "uv_view.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <type_traits>
#include <vector>

static_assert(std::is_base_of<ISceneView, ModelView>::value,
              "ModelView должен реализовывать ISceneView");
static_assert(std::is_base_of<ISceneView, UvView>::value,
              "UvView должен реализовывать ISceneView");

namespace {

bool g_ok = true;

void check(const char* name, bool cond) {
    std::printf("%s: %s\n", cond ? "PASS" : "FAIL", name);
    if (!cond) g_ok = false;
}

// --- CPU-часть: детектор проблем (без GL) ---
// Детектор ОТНОСИТЕЛЬНЫЙ: вывернутый = обход, противоположный доминирующему
// в модели (а не абсолютная площадь ≤ 0 — та зависит от конвенции формата).
void cpu_tests() {
    std::vector<glm::vec3> normal, out, flipped;

    // Квад, равномерный CCW-обход: все рёбра normal.
    {
        std::vector<glm::vec2> uv = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        std::vector<unsigned> idx = {0, 1, 2, 0, 2, 3};
        build_uv_lines(uv, idx, normal, out, flipped);
        check("quad CCW: все рёбра normal (12)", normal.size() == 12);
        check("quad CCW: нет out/flipped", out.empty() && flipped.empty());
    }
    // Равномерный CW-обход (как glTF после переворота V у Assimp): ВСЕ normal,
    // не вывернутые — ключевой регресс против ложных срабатываний.
    {
        std::vector<glm::vec2> uv = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
        std::vector<unsigned> idx = {0, 1, 2, 0, 2, 3};
        build_uv_lines(uv, idx, normal, out, flipped);
        check("quad CW (glTF): все normal, нет flipped", normal.size() == 12 && flipped.empty());
    }
    // UV вне [0,1] → out (приоритет над обходом).
    {
        std::vector<glm::vec2> uv = {{0, 0}, {1, 0}, {0.5f, 1.5f}};
        std::vector<unsigned> idx = {0, 1, 2};
        build_uv_lines(uv, idx, normal, out, flipped);
        check("outside: рёбра в out (6)", out.size() == 6 && normal.empty() && flipped.empty());
    }
    // Вывернутый остров: большинство CCW + один CW → CW в flipped.
    {
        std::vector<glm::vec2> uv = {
            {0, 0}, {0.4f, 0}, {0, 0.4f},          // tri0 CCW (+)
            {0.6f, 0}, {1, 0}, {0.6f, 0.4f},       // tri1 CCW (+)
            {0, 0.6f}, {0, 1}, {0.4f, 0.6f}        // tri2 CW  (−) → вывернутый
        };
        std::vector<unsigned> idx = {0, 1, 2, 3, 4, 5, 6, 7, 8};
        build_uv_lines(uv, idx, normal, out, flipped);
        check("flipped minority: CW-остров в flipped (6)", flipped.size() == 6);
        check("flipped minority: остальные normal (12)", normal.size() == 12 && out.empty());
    }
    // Вырожденный (коллинеарные UV, площадь 0) среди CCW → flipped.
    {
        std::vector<glm::vec2> uv = {
            {0, 0}, {0.5f, 0}, {0, 0.5f},          // tri0 CCW (+)
            {0.6f, 0.6f}, {0.8f, 0.6f}, {1, 0.6f}  // tri1 вырожденный (0)
        };
        std::vector<unsigned> idx = {0, 1, 2, 3, 4, 5};
        build_uv_lines(uv, idx, normal, out, flipped);
        check("degenerate: площадь 0 → flipped (6)", flipped.size() == 6 && normal.size() == 6);
    }
    // Битые индексы пропускаются.
    {
        std::vector<glm::vec2> uv = {{0, 0}, {1, 0}};
        std::vector<unsigned> idx = {0, 1, 99};
        build_uv_lines(uv, idx, normal, out, flipped);
        check("bad index: пропуск", normal.empty() && out.empty() && flipped.empty());
    }
}

// --- GL-часть ---
GLuint make_fbo(int W, int H, GLuint& color, GLuint& depth) {
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glGenRenderbuffers(1, &depth);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    return fbo;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: uv_view_test <model.glb>\n");
        return 1;
    }
    cpu_tests();   // детектор не требует GL

    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "uv-view-test", nullptr, nullptr);
    if (!window) { glfwTerminate(); return 1; }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) return 1;

    const int W = 128, H = 128;
    GLuint color = 0, depth = 0;
    GLuint fbo = make_fbo(W, H, color, depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 1;
    glViewport(0, 0, W, H);

    std::vector<unsigned char> px(static_cast<size_t>(W) * H * 4);
    auto sample = [&](int x, int y) {
        const size_t i = (static_cast<size_t>(y) * W + x) * 4;
        return glm::ivec3(px[i], px[i + 1], px[i + 2]);
    };
    auto read = [&]() { glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); };

    Settings settings;   // дефолты [uv]: фон тёмный, линии 0.85, out красный, flipped оранжевый

    // --- (2) Квад с текстурой: фон-текстура + сетка UV ---
    {
        Model model;
        if (!model.load(argv[1])) return 1;
        UvView uv(model, settings);
        uv.init(W, H);
        uv.on_enter();
        uv.draw(W, H);
        read();

        // Текстура на квадрате [0,1]: верх красный, низ синь (как render_test).
        const glm::ivec3 top = sample(W / 2, H * 3 / 4);
        const glm::ivec3 bottom = sample(W / 2, H / 4);
        std::printf("uv texture top=(%d,%d,%d) bottom=(%d,%d,%d)\n",
                    top.r, top.g, top.b, bottom.r, bottom.g, bottom.b);
        check("texture: верх красный", top.r > 200 && top.b < 60);
        check("texture: низ синий", bottom.b > 200 && bottom.r < 60);

        // Фон вне квадрата (угол) — цвет uv_background (~20,20,23).
        const glm::ivec3 corner = sample(1, 1);
        check("background: угол вне квадрата тёмный",
              corner.r < 45 && corner.g < 45 && corner.b < 45);

        // Сетка UV присутствует: серые пиксели (line_color ~217, r≈g≈b).
        int gray = 0;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const glm::ivec3 p = sample(x, y);
                const int mn = std::min({p.r, p.g, p.b});
                const int mx = std::max({p.r, p.g, p.b});
                if (mn > 180 && mx - mn < 30) ++gray;
            }
        }
        std::printf("uv wireframe gray pixels=%d\n", gray);
        check("wireframe: рёбра UV отрисованы", gray > 0);

        // Заголовок сцены содержит имя/номер меша и подсказки.
        const std::string t = uv.title();
        check("title: содержит UV и подсказку Tab", t.find("UV") != std::string::npos &&
              t.find("Tab") != std::string::npos);
        uv.destroy();
        model.clear();
    }

    // --- (3) Меш с «плохими» UV: подсветка out (красный) и flipped (оранжевый) ---
    {
        Model bad;
        std::vector<Vertex> verts(6);
        for (auto& v : verts) { v.position = {0, 0, 0}; v.normal = {0, 0, 1}; }
        // Треугольник 0: UV вне [0,1] (u=1.2) → out.
        verts[0].uv = {0.2f, 0.3f}; verts[1].uv = {0.8f, 0.3f}; verts[2].uv = {1.2f, 0.7f};
        // Треугольник 1: вывернутый обход (площадь < 0), внутри [0,1] → flipped.
        verts[3].uv = {0.2f, 0.6f}; verts[4].uv = {0.2f, 0.9f}; verts[5].uv = {0.7f, 0.6f};
        std::vector<unsigned> idx = {0, 1, 2, 3, 4, 5};
        bad.meshes.push_back(Model::upload(verts, idx, 0, glm::vec3(0.8f)));

        UvView uv(bad, settings);
        uv.init(W, H);
        uv.on_enter();
        uv.draw(W, H);
        read();

        int red = 0, orange = 0;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const glm::ivec3 p = sample(x, y);
                // out_color (232,66,89): красный с умеренным g/b.
                if (p.r > 200 && p.g > 40 && p.g < 110 && p.b > 55 && p.b < 125) ++red;
                // flipped_color (255,140,26): оранжевый (высокий r, средний g, низкий b).
                if (p.r > 230 && p.g > 110 && p.g < 175 && p.b < 70) ++orange;
            }
        }
        std::printf("uv problem pixels red(out)=%d orange(flipped)=%d\n", red, orange);
        check("problems: UV вне [0,1] подсвечены красным", red > 0);
        check("problems: вывернутые подсвечены оранжевым", orange > 0);
        uv.destroy();
        bad.clear();
    }

    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &color);
    glDeleteRenderbuffers(1, &depth);
    glfwDestroyWindow(window);
    glfwTerminate();
    std::printf(g_ok ? "ALL PASS\n" : "SOME FAILED\n");
    return g_ok ? 0 : 1;
}
