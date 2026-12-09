// Песочный тест запуска утилит регистрации из GL-процесса (как приложение):
// скрытое окно GLFW + GL-контекст + фоновая нить с аллокациями, затем
// register/unregister СТРОГО в песочнице /tmp (XDG_DATA_HOME/XDG_CONFIG_HOME
// подменены; реальная система не затрагивается). Опрос вех показывает,
// на каком шаге происходит зависание, если оно есть.
#include "desktop_integration.hpp"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    const fs::path sandbox = fs::temp_directory_path() /
                             ("gv_spawn_test_" + std::to_string(::getpid()));
    const std::string data = (sandbox / "data").string();
    const std::string config = (sandbox / "config").string();
    fs::create_directories(data);
    fs::create_directories(config);
    ::setenv("XDG_DATA_HOME", data.c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", config.c_str(), 1);

    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* w = glfwCreateWindow(640, 480, "spawn-test", nullptr, nullptr);
    if (!w) { std::fprintf(stderr, "no window\n"); return 1; }
    glfwMakeContextCurrent(w);
    gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress));

    // Фоновые аллокации — имитация нитей Mesa/GTK приложения.
    std::atomic<bool> stop{false};
    std::thread noise([&] { while (!stop.load()) { void* p = std::malloc(64); std::free(p); } });

    auto di = create_desktop_integration();
    const auto t0 = std::chrono::steady_clock::now();
    const auto ms = [&] {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - t0).count();
    };
    const auto exists = [&](const std::string& p) { return fs::exists(p); };
    const auto has_line = [&](const std::string& path, const std::string& sub) {
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) if (line.find(sub) != std::string::npos) return true;
        return false;
    };

    // Вехи регистрации: файл .desktop → MIME-пакет (просто кладётся, база НЕ
    // пересобирается) → строки в mimeapps.list → mimeinfo.cache
    // (update-desktop-database). Веха globs2-fbx остаётся для наглядности:
    // без пересборки базы она не появляется.
    const std::string desktop = data + "/applications/gremlin-viewer.desktop";
    const std::string mimepkg = data + "/mime/packages/gremlin-viewer.xml";
    const std::string globs = data + "/mime/globs2";
    const std::string mimeapps = config + "/mimeapps.list";
    const std::string cache = data + "/applications/mimeinfo.cache";

    std::atomic<bool> reg_done{false}, unreg_done{false};
    std::string reg_err, unreg_err;
    bool reg_ok = false, unreg_ok = false;

    std::thread worker([&] {
        reg_ok = di->register_associations(reg_err);
        reg_done = true;
        std::fprintf(stderr, "[%lldms] register ok=%d err=%s\n", ms(), reg_ok, reg_err.c_str());
        // Повторная регистрация: пакет не менялся — пересборка базы пропускается.
        reg_ok = di->register_associations(reg_err) && reg_ok;
        std::fprintf(stderr, "[%lldms] re-register ok=%d err=%s\n", ms(), reg_ok, reg_err.c_str());
        unreg_ok = di->unregister_associations(unreg_err);
        // Повторная отмена по чистой системе — тоже без пересборки баз.
        unreg_ok = di->unregister_associations(unreg_err) && unreg_ok;
        unreg_done = true;
        std::fprintf(stderr, "[%lldms] unregister x2 ok=%d err=%s\n", ms(), unreg_ok, unreg_err.c_str());
    });

    // Опрос вех до 30 с: показываем, докуда дошло, если воркер завис.
    bool prev[5] = {false, false, false, false, false};
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!unreg_done.load() && std::chrono::steady_clock::now() < deadline) {
        const bool now[5] = {exists(desktop), exists(mimepkg),
                             has_line(globs, "x-fbx"), has_line(mimeapps, "gremlin-viewer"),
                             exists(cache)};
        const char* names[5] = {"desktop", "mimepkg", "globs2-fbx", "mimeapps", "mimeinfo.cache"};
        for (int i = 0; i < 5; ++i) {
            if (now[i] != prev[i]) {
                std::fprintf(stderr, "[%lldms] %s: %s\n", ms(), names[i], now[i] ? "+" : "-");
                prev[i] = now[i];
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    const bool finished = unreg_done.load();
    if (!finished) std::fprintf(stderr, "TIMEOUT: воркер завис (регистр. done=%d)\n", reg_done.load());
    stop = true;
    noise.join();
    if (finished) worker.join();
    else worker.detach();  // зависший воркер не блокирует выход

    glfwDestroyWindow(w);
    glfwTerminate();
    ::unsetenv("XDG_DATA_HOME");
    ::unsetenv("XDG_CONFIG_HOME");
    std::error_code ec;
    fs::remove_all(sandbox, ec);

    const bool ok = finished && reg_ok && unreg_ok &&
                    !exists(desktop) && !exists(mimepkg) && !has_line(mimeapps, "gremlin-viewer");
    std::printf(ok ? "PASS: утилиты регистрации/отмены отрабатывают из GL-процесса\n"
                   : "FAIL: зависание или ошибка запуска утилит\n");
    return ok ? 0 : 1;
}