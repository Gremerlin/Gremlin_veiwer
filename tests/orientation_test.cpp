// Ориентация модели: колонна из GLB должна стоять вдоль Z (Z-up мир).
// Проверяем AABB: высота по Z > 1.9, поперечные размеры < 0.6.
// Два ассета: yup (обычный glTF) и blender (корень повёрнут на −90°X).
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "model.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: orientation_test <pillar.glb>\n");
        return 1;
    }
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "orientation-test", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) return 1;

    Model model;
    if (!model.load(argv[1])) return 1;
    const glm::vec3 size = model.aabb_max - model.aabb_min;
    std::printf("aabb size: x=%.3f y=%.3f z=%.3f\n", size.x, size.y, size.z);
    const bool ok = size.z > 1.9f && size.x < 0.6f && size.y < 0.6f;
    std::printf(ok ? "PASS: модель стоит вдоль Z\n" : "FAIL: модель лежит\n");

    model.clear();
    glfwDestroyWindow(window);
    glfwTerminate();
    return ok ? 0 : 1;
}
