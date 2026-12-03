#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "camera.hpp"
#include "gizmo.hpp"
#include "grid.hpp"
#include "model.hpp"
#include "shader.hpp"
#include "ui.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <iostream>
#include <memory>
#include <string>

namespace {
struct ViewAnim {
    bool active = false;
    double t0 = 0.0;
    float from_yaw = 0.0f, from_pitch = 0.0f;
    float to_yaw = 0.0f, to_pitch = 0.0f;
};

struct App {
    OrbitCamera camera;
    Model model;
    Grid grid;
    ViewGizmo gizmo;
    Ui ui;
    Shader mesh_shader;
    Shader line_shader;
    ViewAnim anim;
    float fill_intensity = 0.35f;
    float focal_mm = 50.0f;
    int ui_drag = -1;
    int ui_hover = -1;
    GLFWcursor* cursor_arrow = nullptr;
    GLFWcursor* cursor_hand = nullptr;
    bool wireframe = false;
    bool show_grid = true;
    bool rotating = false;
    bool panning = false;
    bool gizmo_drag = false;
    bool gizmo_moved = false;
    int gizmo_face = -1;
    double gizmo_press_x = 0.0;
    double gizmo_press_y = 0.0;
    double last_x = 0.0;
    double last_y = 0.0;
    int width = 1280;
    int height = 720;
    std::string pending_file;
};

App* g_app = nullptr;

void framebuffer_size(GLFWwindow*, int w, int h) {
    g_app->width = std::max(w, 1);
    g_app->height = std::max(h, 1);
    glViewport(0, 0, g_app->width, g_app->height);
}

void start_view_anim(int face) {
    float yaw = 0.0f, pitch = 0.0f;
    ViewGizmo::view_angles(face, yaw, pitch);
    const float dyaw = std::fmod(yaw - g_app->camera.yaw + 540.0f, 360.0f) - 180.0f;
    g_app->anim.active = true;
    g_app->anim.t0 = glfwGetTime();
    g_app->anim.from_yaw = g_app->camera.yaw;
    g_app->anim.from_pitch = g_app->camera.pitch;
    g_app->anim.to_yaw = g_app->camera.yaw + dyaw;
    g_app->anim.to_pitch = pitch;
}

void cursor_pos(GLFWwindow* window, double x, double y) {
    const float dx = static_cast<float>(x - g_app->last_x);
    const float dy = static_cast<float>(y - g_app->last_y);
    g_app->last_x = x;
    g_app->last_y = y;
    if (g_app->ui_drag >= 0) {
        const float v = g_app->ui.value_from_x(g_app->ui_drag, x, g_app->width);
        if (g_app->ui_drag == 0) g_app->fill_intensity = v;
        else g_app->focal_mm = v;
    } else if (g_app->panning) {
        g_app->camera.pan(dx, dy, static_cast<float>(g_app->height));
    } else if (g_app->rotating) {
        g_app->camera.orbit(dx, dy);
    } else if (g_app->gizmo_drag) {
        g_app->camera.orbit(dx, dy);
        const double mdx = x - g_app->gizmo_press_x;
        const double mdy = y - g_app->gizmo_press_y;
        if (mdx * mdx + mdy * mdy > 16.0) g_app->gizmo_moved = true;
    } else {
        const int slider = g_app->ui.hit(x, y, g_app->width, g_app->height);
        const int face = slider >= 0 ? -1
            : g_app->gizmo.pick(x, y, g_app->camera, g_app->width, g_app->height, g_app->focal_mm);
        if (slider != g_app->ui_hover || face != g_app->gizmo.hover()) {
            g_app->ui_hover = slider;
            g_app->gizmo.set_hover(face);
            glfwSetCursor(window, (slider >= 0 || face >= 0) ? g_app->cursor_hand : g_app->cursor_arrow);
        }
    }
}

void mouse_button(GLFWwindow* window, int button, int action, int mods) {
    if (action == GLFW_PRESS) {
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            double x = 0.0, y = 0.0;
            glfwGetCursorPos(window, &x, &y);
            const int slider = g_app->ui.hit(x, y, g_app->width, g_app->height);
            if (slider >= 0) {
                g_app->ui_drag = slider;
                const float v = g_app->ui.value_from_x(slider, x, g_app->width);
                if (slider == 0) g_app->fill_intensity = v;
                else g_app->focal_mm = v;
            } else if (mods & GLFW_MOD_SHIFT) {
                g_app->panning = true;
            } else {
                const int face = g_app->gizmo.pick(x, y, g_app->camera, g_app->width, g_app->height,
                                                   g_app->focal_mm);
                if (face >= 0) {
                    g_app->anim.active = false;
                    g_app->gizmo_drag = true;
                    g_app->gizmo_moved = false;
                    g_app->gizmo_face = face;
                    g_app->gizmo_press_x = x;
                    g_app->gizmo_press_y = y;
                } else {
                    g_app->anim.active = false;
                    g_app->rotating = true;
                    g_app->gizmo.set_hover(-1);
                    glfwSetCursor(window, g_app->cursor_arrow);
                }
            }
        } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
            g_app->panning = true;
        }
        glfwGetCursorPos(window, &g_app->last_x, &g_app->last_y);
    } else if (action == GLFW_RELEASE) {
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            // Клик без движения — снап к виду грани; drag — свободное вращение.
            if (g_app->gizmo_drag && !g_app->gizmo_moved) {
                start_view_anim(g_app->gizmo_face);
            }
            g_app->rotating = false;
            g_app->panning = false;
            g_app->gizmo_drag = false;
            g_app->ui_drag = -1;
        } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
            g_app->panning = false;
        }
    }
}

void scroll(GLFWwindow*, double, double yoff) {
    g_app->camera.zoom(static_cast<float>(yoff));
}

void key_callback(GLFWwindow* window, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window, GLFW_TRUE);
    if (key == GLFW_KEY_W) g_app->wireframe = !g_app->wireframe;
    if (key == GLFW_KEY_G) g_app->show_grid = !g_app->show_grid;
    if (key == GLFW_KEY_F || key == GLFW_KEY_R) {
        g_app->anim.active = false;
        g_app->camera.fit(g_app->model.aabb_min, g_app->model.aabb_max);
    }
}

void drop_callback(GLFWwindow*, int count, const char** paths) {
    if (count > 0 && paths[0]) {
        g_app->pending_file = paths[0];
    }
}

void set_title(GLFWwindow* window, const std::string& path) {
    glfwSetWindowTitle(window, ("model-viewer — " + path).c_str());
}

bool load_into_app(GLFWwindow* window, const std::string& file) {
    if (!g_app->model.load(file)) {
        return false;
    }
    set_title(window, file);
    std::cout << "Загружено: " << file << std::endl;
    return true;
}
}  // namespace

int main(int argc, char** argv) {
    if (!glfwInit()) {
        std::cerr << "Не удалось инициализировать GLFW" << std::endl;
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "model-viewer", nullptr, nullptr);
    if (!window) {
        std::cerr << "Не удалось создать окно. Нужен OpenGL 3.3." << std::endl;
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        std::cerr << "Не удалось загрузить OpenGL" << std::endl;
        return 1;
    }

    App app;
    g_app = &app;
    glfwGetFramebufferSize(window, &app.width, &app.height);
    glViewport(0, 0, app.width, app.height);

    glfwSetFramebufferSizeCallback(window, framebuffer_size);
    glfwSetCursorPosCallback(window, cursor_pos);
    glfwSetMouseButtonCallback(window, mouse_button);
    glfwSetScrollCallback(window, scroll);
    glfwSetKeyCallback(window, key_callback);
    glfwSetDropCallback(window, drop_callback);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_CULL_FACE);

    app.mesh_shader = Shader(kVertexShader, kFragmentShader);
    app.line_shader = Shader(kLineVertexShader, kLineFragmentShader);
    app.gizmo.init();
    app.ui.init();
    app.cursor_arrow = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
    app.cursor_hand = glfwCreateStandardCursor(GLFW_HAND_CURSOR);

    if (argc > 1) {
        if (load_into_app(window, argv[1])) {
            app.camera.fit(app.model.aabb_min, app.model.aabb_max);
        } else {
            app.model.load_goblin();
            app.camera.fit(app.model.aabb_min, app.model.aabb_max);
            set_title(window, "гоблин (не удалось открыть файл)");
        }
    } else {
        app.model.load_goblin();
        app.camera.fit(app.model.aabb_min, app.model.aabb_max);
        set_title(window, "гоблин — перетащите модель в окно");
        std::cout << "Перетащите OBJ/glTF/FBX в окно или укажите путь аргументом.\n";
    }
    // Сетка фиксированного размера: загрузка модели не меняет масштаб сцены.
    app.grid.build(10.0f, 20);

    while (!glfwWindowShouldClose(window)) {
        if (!app.pending_file.empty()) {
            load_into_app(window, app.pending_file);
            app.pending_file.clear();
        }

        if (app.anim.active) {
            double k = (glfwGetTime() - app.anim.t0) / 0.3;
            if (k >= 1.0) {
                k = 1.0;
                app.anim.active = false;
            }
            const float e = static_cast<float>(k * k * (3.0 - 2.0 * k));
            app.camera.yaw = app.anim.from_yaw + (app.anim.to_yaw - app.anim.from_yaw) * e;
            app.camera.pitch = app.anim.from_pitch + (app.anim.to_pitch - app.anim.from_pitch) * e;
        }

        glClearColor(0.11f, 0.12f, 0.14f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        const float aspect = static_cast<float>(app.width) / static_cast<float>(app.height);
        // Объектив как в Blender: сенсор 36 мм, фокусное расстояние в мм.
        const float fov_y = 2.0f * std::atan((36.0f / aspect) / (2.0f * app.focal_mm));
        const glm::mat4 proj = glm::perspective(fov_y, aspect, 0.01f, app.camera.max_distance * 4.0f);
        const glm::mat4 view = app.camera.view();
        const glm::mat4 model(1.0f);

        if (app.show_grid) {
            app.line_shader.use();
            app.line_shader.set_mat4("uView", view);
            app.line_shader.set_mat4("uProj", proj);
            app.line_shader.set_vec3("uColor", glm::vec3(0.28f, 0.30f, 0.34f));
            glDisable(GL_CULL_FACE);
            app.grid.draw();
            glEnable(GL_CULL_FACE);
        }

        glPolygonMode(GL_FRONT_AND_BACK, app.wireframe ? GL_LINE : GL_FILL);
        app.mesh_shader.use();
        app.mesh_shader.set_mat4("uModel", model);
        app.mesh_shader.set_mat4("uView", view);
        app.mesh_shader.set_mat4("uProj", proj);
        app.mesh_shader.set_vec3("uCamPos", app.camera.position());
        app.mesh_shader.set_vec3("uLightDir", glm::vec3(-0.35f, -0.4f, -0.8f));
        app.mesh_shader.set_vec3("uFillDir", glm::vec3(0.6f, 0.5f, -0.35f));
        app.mesh_shader.set_float("uFillIntensity", app.fill_intensity);
        app.mesh_shader.set_int("uTex", 0);
        app.mesh_shader.set_int("uUseLighting", app.wireframe ? 0 : 1);

        for (const auto& mesh : app.model.meshes) {
            app.mesh_shader.set_vec3("uAlbedo", mesh.albedo);
            app.mesh_shader.set_int("uHasTex", mesh.has_texture ? 1 : 0);
            mesh.draw();
        }
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

        app.gizmo.draw(app.camera, app.width, app.height, app.focal_mm);
        const float ui_values[Ui::kSliderCount] = {app.fill_intensity, app.focal_mm};
        app.ui.draw(app.width, app.height, ui_values, app.ui_hover, app.ui_drag);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    app.model.clear();
    app.grid.destroy();
    app.gizmo.destroy();
    app.ui.destroy();
    glfwDestroyCursor(app.cursor_arrow);
    glfwDestroyCursor(app.cursor_hand);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
