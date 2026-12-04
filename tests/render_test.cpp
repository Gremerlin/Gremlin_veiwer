// Ориентация текстуры: рендерим тестовый квад (верх картинки красный, низ
// синий) в скрытое окно + FBO и проверяем пиксели: верх экрана красный,
// низ синий. Ловит переворот UV/текстур при импорте Assimp.
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "model.hpp"
#include "shader.hpp"
#include "shader_sources.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: render_test <model.glb>\n");
        return 1;
    }
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "render-test", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "no OpenGL 3.3 context\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) return 1;

    Model model;
    if (!model.load(argv[1])) return 1;

    const int W = 128, H = 128;
    GLuint fbo = 0, color = 0, depth = 0;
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
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 1;

    glViewport(0, 0, W, H);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glClearColor(0.11f, 0.12f, 0.14f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Квад после to_blender лежит в плоскости XZ; смотрим сверху (+Y).
    // Экранный верх соответствует исходному низу квада (glTF v=0 = верх картинки).
    const glm::mat4 proj = glm::ortho(-1.2f, 1.2f, -1.2f, 1.2f, 0.1f, 10.0f);
    const glm::mat4 view = glm::lookAt(glm::vec3(0, 3, 0), glm::vec3(0), glm::vec3(0, 0, -1));

    Shader shader(kVertexShader, kFragmentShader);
    shader.use();
    shader.set_mat4("uView", view);
    shader.set_mat4("uProj", proj);
    shader.set_vec3("uCamPos", glm::vec3(0, 3, 0));
    shader.set_vec3("uLightDir", glm::vec3(-0.35f, -0.4f, -0.8f));
    shader.set_int("uTex", 0);
    shader.set_int("uUseLighting", 0);
    for (const auto& mesh : model.meshes) {
        // Вершины квада локальные; мировое положение — матрица нода.
        shader.set_mat4("uModel", model.mesh_transform(mesh));
        shader.set_vec3("uAlbedo", mesh.albedo);
        shader.set_int("uHasTex", mesh.has_texture ? 1 : 0);
        mesh.draw();
    }

    std::vector<unsigned char> px(static_cast<size_t>(W) * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());

    auto sample = [&](int x, int y) {
        const size_t i = (static_cast<size_t>(y) * W + x) * 4;
        return glm::ivec3(px[i], px[i + 1], px[i + 2]);
    };
    // glReadPixels: y=0 — низ экрана. Верх экрана должен быть красным, низ — синим.
    const glm::ivec3 top = sample(W / 2, H * 3 / 4);
    const glm::ivec3 bottom = sample(W / 2, H / 4);
    std::printf("screen top rgb=(%d,%d,%d), bottom rgb=(%d,%d,%d)\n",
                top.r, top.g, top.b, bottom.r, bottom.g, bottom.b);

    const bool ok = top.r > 200 && top.b < 60 && bottom.b > 200 && bottom.r < 60;
    std::printf(ok ? "PASS: ориентация текстуры корректна\n"
                   : "FAIL: текстура перевёрнута или не отрисована\n");

    model.clear();
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &color);
    glDeleteRenderbuffers(1, &depth);
    glfwDestroyWindow(window);
    glfwTerminate();
    return ok ? 0 : 1;
}
