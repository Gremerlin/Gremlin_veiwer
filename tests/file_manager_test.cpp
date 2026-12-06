// Тест сцены-файл-менеджера (FileManagerView) и листинга каталогов.
//  1) CPU (без GL): scan_model_dir — только папки и файлы моделей,
//     папки первыми, алфавитный порядок, скрытые записи пропускаются,
//     несуществующий каталог → пустой список.
//  2) GL-список (backend=gl, offscreen): фон сцены, полоса выделения,
//     навигация стрелками, вход в папку по Enter, загрузка файла через
//     колбэк open_file (Enter и двойной клик).
//  3) ImGui-список (backend=imgui, offscreen): отрисовка, кириллица шрифта,
//     активация двойным кликом, загрузка файла клавишами.
//  4) static_assert: FileManagerView — наследник ISceneView (шов сцен);
//     GlFileListUi/ImGuiFileListUi — наследники IFileListUi (шов списка).
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "file_manager_view.hpp"
#include "gl_file_list.hpp"
#include "imgui.h"
#include "imgui_file_list.hpp"
#include "imgui_panel.hpp"
#include "model.hpp"
#include "scene_view.hpp"
#include "settings.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <type_traits>
#include <vector>

static_assert(std::is_base_of<ISceneView, FileManagerView>::value,
              "FileManagerView должен реализовывать ISceneView");
static_assert(std::is_base_of<IFileListUi, GlFileListUi>::value,
              "GlFileListUi должен реализовывать IFileListUi");
static_assert(std::is_base_of<IFileListUi, ImGuiFileListUi>::value,
              "ImGuiFileListUi должен реализовывать IFileListUi");

namespace {

bool g_ok = true;

void check(const char* name, bool cond) {
    std::printf("%s: %s\n", cond ? "PASS" : "FAIL", name);
    if (!cond) g_ok = false;
}

// Временный каталог с тестовым содержимым (убирается в конце теста).
std::filesystem::path make_tree() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "fm_test_tree";
    fs::remove_all(root);
    fs::create_directories(root / "z_dir");
    fs::create_directories(root / "a_dir");
    fs::create_directories(root / ".hidden_dir");
    const char* files[] = {"model.glb", "mesh.obj", "anim.fbx", "scene.gltf",
                           "notes.txt", "UPPER.GLB", ".hidden.glb"};
    for (const char* f : files) {
        std::ofstream out(root / f);
        out << "x";
    }
    return root;
}

// --- CPU-часть: листинг (без GL) ---
void cpu_tests(const std::filesystem::path& root) {
    const auto entries = scan_model_dir(root.string());
    // Ожидание: a_dir, z_dir (папки по алфавиту), затем anim.fbx, mesh.obj,
    // model.glb, scene.gltf, UPPER.GLB (файлы по алфавиту без учёта регистра).
    // notes.txt (не модель), .hidden* (скрытые) — отфильтрованы.
    const std::vector<std::string> want = {
        "a_dir", "z_dir", "anim.fbx", "mesh.obj", "model.glb", "scene.gltf", "UPPER.GLB"};
    bool same = entries.size() == want.size();
    for (size_t i = 0; same && i < want.size(); ++i) same = entries[i].name == want[i];
    check("scan: состав и порядок (папки первыми, алфавит)", same);
    check("scan: папки помечены is_dir", entries.size() >= 2 &&
          entries[0].is_dir && entries[1].is_dir && !entries[2].is_dir);
    check("scan: несуществующий каталог → пусто",
          scan_model_dir((root / "no_such_dir").string()).empty());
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

int main() {
    namespace fs = std::filesystem;
    const fs::path root = make_tree();
    cpu_tests(root);

    if (!glfwInit()) { fs::remove_all(root); return 1; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    // Размер окна = размер FBO: ImGui берёт DisplaySize из окна GLFW
    // (иначе мышь вне «дисплея» и hover не работает — как в imgui_panel_test).
    const int W = 256, H = 256;
    GLFWwindow* window = glfwCreateWindow(W, H, "fm-test", nullptr, nullptr);
    if (!window) { glfwTerminate(); fs::remove_all(root); return 1; }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) return 1;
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

    Settings settings;
    settings.panel_backend = "gl";   // GL-список: пиксельные проверки раскладки
    settings.fm_start_dir = root.string();
    Model model;   // пустая модель: менеджер читает только path (стартовый каталог)

    // Колбэк загрузки: запоминает путь, успех имитируем true.
    std::string opened;
    FileManagerView fm(model, settings, [&](const std::string& p) {
        opened = p;
        return true;
    });
    fm.init(W, H);
    fm.on_enter();
    fm.draw(W, H);
    read();

    // Фон сцены — тёмный (fm_background ~20,20,23): угол вне строк.
    const glm::ivec3 corner = sample(W - 2, H - 2);
    check("background: тёмный фон сцены", corner.r < 45 && corner.g < 45 && corner.b < 45);

    // Полоса выделения первой строки («..»): синий Blender с альфой 0.45
    // поверх тёмного фона → r<g<b, b заметно выше фона. Строка 0: GLFW y 40..64
    // → GL y 192..216; берём середину полосы справа (где нет текста).
    const glm::ivec3 sel = sample(W - 20, H - 52);
    std::printf("selection pixel=(%d,%d,%d)\n", sel.r, sel.g, sel.b);
    check("selection: полоса выделения синяя", sel.b > sel.r + 20 && sel.b > 60);

    // Навигация: вниз → выделение на строке 1 (a_dir), вверх → обратно.
    fm.on_key(GLFW_KEY_DOWN, GLFW_PRESS, 0);
    fm.draw(W, H);
    read();
    const glm::ivec3 sel1 = sample(W - 20, H - 52 - 24);
    check("nav: Down двигает выделение на строку ниже", sel1.b > sel1.r + 20 && sel1.b > 60);
    fm.on_key(GLFW_KEY_UP, GLFW_PRESS, 0);

    // Enter на «..» не должен ломать сцену; входим в a_dir кликом+Enter:
    // строка 1 = a_dir (GLFW y 64..88 → GL y 168..192).
    fm.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0, 100.0, 76.0, W, H);
    fm.on_key(GLFW_KEY_ENTER, GLFW_PRESS, 0);
    check("enter: вход в папку (title содержит a_dir)",
          fm.title().find("a_dir") != std::string::npos);

    // Backspace — возврат в корень тестового дерева.
    fm.on_key(GLFW_KEY_BACKSPACE, GLFW_PRESS, 0);
    check("backspace: возврат в родительский каталог",
          fm.title().find(root.string()) != std::string::npos);

    // Выбор файла: строки корня — «..», a_dir, z_dir, anim.fbx, mesh.obj,
    // model.glb (индекс 5). Кликаем по model.glb (GLFW y 40+5*24+12 = 172)
    // и жмём Enter → колбэк получает полный путь.
    fm.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0, 100.0, 172.0, W, H);
    fm.on_key(GLFW_KEY_ENTER, GLFW_PRESS, 0);
    check("open: Enter на файле вызывает колбэк с путём",
          opened == (root / "model.glb").string());

    // Двойной клик по файлу тоже открывает (mesh.obj — строка 4, y 148).
    opened.clear();
    fm.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0, 100.0, 148.0, W, H);
    fm.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0, 100.0, 148.0, W, H);
    check("open: двойной клик открывает файл",
          opened == (root / "mesh.obj").string());

    fm.destroy();

    // --- (3) ImGui-список (backend=imgui): отрисовка, кириллица, двойной клик ---
    {
        Settings is;
        is.panel_backend = "imgui";
        is.fm_start_dir = root.string();
        // Контекст + шрифт (кириллица) создаёт панель — как в приложении
        // (ModelView инициализируется первой). Саму панель не рисуем.
        ImGuiPanel ctx(window);
        ctx.init();

        std::string opened2;
        FileManagerView fm2(model, is, [&](const std::string& p) {
            opened2 = p;
            return true;
        });
        fm2.init(W, H);
        fm2.on_enter();
        fm2.draw(W, H);
        fm2.draw(W, H);   // первое окно ImGui измеряет размер — рисуем два кадра
        read();
        int non_bg = 0;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const glm::ivec3 p = sample(x, y);
                if (std::abs(p.r - 20) > 8 || std::abs(p.g - 20) > 8 ||
                    std::abs(p.b - 23) > 8) ++non_bg;
            }
        }
        std::printf("imgui non-bg pixels=%d\n", non_bg);
        check("imgui: список отрисован", non_bg > 200);

        // Шрифт знает кириллицу (DejaVu из дефолтов [imgui]).
        ImGuiIO& io = ImGui::GetIO();
        check("imgui: шрифт знает кириллицу",
              !io.Fonts->Fonts.empty() &&
              io.Fonts->Fonts[0]->FindGlyph(static_cast<ImWchar>(L'Ж')) != nullptr);

        // Двойной клик по строке списка активирует её. Раскладка ImGui не
        // фиксирована в пикселях — сканируем y, пока заголовок не сменится
        // (вход в папку/«..») или колбэк не получит файл.
        const std::string root_title = fm2.title();
        bool activated = false;
        for (int y = 30; y < 130 && !activated; y += 2) {
            io.AddMousePosEvent(100.0f, static_cast<float>(y));
            for (int click = 0; click < 2; ++click) {
                io.AddMouseButtonEvent(0, true);
                fm2.draw(W, H);
                io.AddMouseButtonEvent(0, false);
                fm2.draw(W, H);
            }
            if (fm2.title() != root_title || !opened2.empty()) activated = true;
        }
        check("imgui: двойной клик открывает строку", activated);
        fm2.destroy();

        // Клавиатурная загрузка на свежем экземпляре (каталог = корень дерева):
        // строки «..», a_dir, z_dir, anim.fbx, mesh.obj, model.glb → 5×Down+Enter.
        opened2.clear();
        FileManagerView fm3(model, is, [&](const std::string& p) {
            opened2 = p;
            return true;
        });
        fm3.init(W, H);
        fm3.on_enter();
        for (int i = 0; i < 5; ++i) fm3.on_key(GLFW_KEY_DOWN, GLFW_PRESS, 0);
        fm3.draw(W, H);
        fm3.on_key(GLFW_KEY_ENTER, GLFW_PRESS, 0);
        check("imgui: Enter на файле вызывает колбэк с путём",
              opened2 == (root / "model.glb").string());
        fm3.destroy();
        ctx.destroy();
    }

    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &color);
    glDeleteRenderbuffers(1, &depth);
    glfwDestroyWindow(window);
    glfwTerminate();
    fs::remove_all(root);
    std::printf(g_ok ? "ALL PASS\n" : "SOME FAILED\n");
    return g_ok ? 0 : 1;
}