cmake_minimum_required(VERSION 3.16)
project(model-viewer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(glfw3 REQUIRED)
find_package(glm REQUIRED)
find_package(assimp REQUIRED)
find_path(STB_INCLUDE_DIR stb_image.h PATH_SUFFIXES stb)
if(NOT STB_INCLUDE_DIR)
  message(FATAL_ERROR "stb_image.h not found. Install with: sudo apt install libstb-dev")
endif()

# ---------------------------------------------------------------------------
# Dear ImGui — сторонняя GUI-библиотека (панель управления, реализация
# ImGuiPanel). Исходники лежат в tools/imgui и в git не попадают;
# скачиваются один раз скриптом: ./scripts/fetch-imgui.sh
# OpenGL3-бэкенд использует СВОЙ встроенный мини-загрузчик GL
# (imgui_impl_opengl3_loader.h) — он не конфликтует с нашим glad.
# ---------------------------------------------------------------------------
set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/tools/imgui)
if(NOT EXISTS ${IMGUI_DIR}/imgui.h)
  message(FATAL_ERROR "Dear ImGui не найден в tools/imgui. Скачайте: ./scripts/fetch-imgui.sh")
endif()

add_library(imgui STATIC
  ${IMGUI_DIR}/imgui.cpp
  ${IMGUI_DIR}/imgui_draw.cpp
  ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp
  ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
  ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
# GLFW_INCLUDE_NONE: glfw3.h не тянет системный GL/gl.h (как и в viewer_lib).
target_compile_definitions(imgui PUBLIC GLFW_INCLUDE_NONE)
target_link_libraries(imgui PUBLIC glfw)
if(UNIX AND NOT APPLE)
  # Встроенный GL-загрузчик бэкенда ищет функции через dlsym/libGL.
  target_link_libraries(imgui PUBLIC dl)
endif()

# ---------------------------------------------------------------------------
# viewer_lib — статическая библиотека со всеми модулями просмотрщика.
# Приложение и тесты линкуют её, поэтому тесты проверяют тот же код,
# который работает в приложении. PUBLIC-настройки (include-пути, определения)
# автоматически наследуются всеми, кто линкует библиотеку.
# ---------------------------------------------------------------------------
add_library(viewer_lib STATIC
  src/app.cpp
  src/animation.cpp
  src/assimp_loader.cpp
  src/camera.cpp
  src/config.cpp
  src/desktop_integration.cpp
  src/font.cpp
  src/gl_panel.cpp
  src/gizmo.cpp
  src/glad.c
  src/goblin.cpp
  src/grid.cpp
  src/grid_pass.cpp
  src/imgui_panel.cpp
  src/lit_mode.cpp
  src/mesh_pass.cpp
  src/model.cpp
  src/model_view.cpp
  src/render_mode.cpp
  src/renderer.cpp
  src/shader.cpp
  src/ssao.cpp
  src/texture.cpp
  src/unlit_ao_mode.cpp
  src/unlit_mode.cpp
  src/uv_view.cpp
  src/wireframe_mode.cpp
)

target_include_directories(viewer_lib PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${STB_INCLUDE_DIR}
)

target_link_libraries(viewer_lib PUBLIC
  glfw
  glm::glm
  assimp::assimp
  imgui
)

if(UNIX AND NOT APPLE)
  target_link_libraries(viewer_lib PUBLIC dl)
endif()

# GLFW_INCLUDE_NONE: GLFW не подключает системный GL/gl.h — вместо него
# используется наш загрузчик glad (иначе конфликт объявлений OpenGL).
target_compile_definitions(viewer_lib PUBLIC GLFW_INCLUDE_NONE)

# ---------------------------------------------------------------------------
# Приложение: тонкий входной файл + библиотека.
# ---------------------------------------------------------------------------
add_executable(model-viewer src/main.cpp)
target_link_libraries(model-viewer PRIVATE viewer_lib)

# ---------------------------------------------------------------------------
# Тесты (offscreen: скрытое GLFW-окно + FBO, результат читается glReadPixels).
# Запуск: cmake --build build && ctest --test-dir build --output-on-failure
# ---------------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
  set(TEST_ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/tests)

  add_executable(uv_probe tests/uv_probe.cpp)
  target_link_libraries(uv_probe PRIVATE viewer_lib)
  add_test(NAME uv_probe COMMAND uv_probe ${TEST_ASSETS}/test_quad.glb)

  add_executable(render_test tests/render_test.cpp)
  target_link_libraries(render_test PRIVATE viewer_lib)
  add_test(NAME render_test COMMAND render_test ${TEST_ASSETS}/test_quad.glb)

  add_executable(orientation_test tests/orientation_test.cpp)
  target_link_libraries(orientation_test PRIVATE viewer_lib)
  add_test(NAME orientation_yup COMMAND orientation_test ${TEST_ASSETS}/test_pillar_yup.glb)
  add_test(NAME orientation_blender COMMAND orientation_test ${TEST_ASSETS}/test_pillar_blender.glb)

  add_executable(gizmo_test tests/gizmo_test.cpp)
  target_link_libraries(gizmo_test PRIVATE viewer_lib)
  add_test(NAME gizmo_test COMMAND gizmo_test)

  add_executable(ui_test tests/ui_test.cpp)
  target_link_libraries(ui_test PRIVATE viewer_lib)
  add_test(NAME ui_test COMMAND ui_test)

  # Панель на Dear ImGui (ImGuiPanel): отрисовка полос, захват ввода,
  # перетаскивание ползунка LENS, кириллица шрифта, нижняя полоса анимаций.
  add_executable(imgui_panel_test tests/imgui_panel_test.cpp)
  target_link_libraries(imgui_panel_test PRIVATE viewer_lib)
  add_test(NAME imgui_panel_test COMMAND imgui_panel_test)

  add_executable(config_test tests/config_test.cpp)
  target_link_libraries(config_test PRIVATE viewer_lib)
  add_test(NAME config_test COMMAND config_test)

  # Ассоциации файлов (без GL и без записи в систему): генерация .desktop и
  # MIME-пакета, экранирование Exec, чистка mimeapps.list, state() на tmp-базе.
  add_executable(desktop_integration_test tests/desktop_integration_test.cpp)
  target_link_libraries(desktop_integration_test PRIVATE viewer_lib)
  add_test(NAME desktop_integration_test COMMAND desktop_integration_test)

  # Запуск утилит регистрации из GL-процесса с нитями (как приложение):
  # строго песочница /tmp (подмена XDG_DATA_HOME/XDG_CONFIG_HOME), не система.
  # Регрессия на зависание fork+exec из многопоточного GL-процесса.
  add_executable(desktop_spawn_test tests/desktop_spawn_test.cpp)
  target_link_libraries(desktop_spawn_test PRIVATE viewer_lib)
  add_test(NAME desktop_spawn_test COMMAND desktop_spawn_test)
  set_tests_properties(desktop_spawn_test PROPERTIES TIMEOUT 60)

  # Камера (без GL): точное вписывание frame (поворот сохраняется, процент
  # заполнения, любые пропорции окна) и полный сброс fit.
  add_executable(camera_test tests/camera_test.cpp)
  target_link_libraries(camera_test PRIVATE viewer_lib)
  add_test(NAME camera_test COMMAND camera_test)

  # Контракт загрузчика (SceneData) — без GL: структура quad и Z-up pillar.
  add_executable(loader_test tests/loader_test.cpp)
  target_link_libraries(loader_test PRIVATE viewer_lib)
  add_test(NAME loader_quad COMMAND loader_test ${TEST_ASSETS}/test_quad.glb quad)
  add_test(NAME loader_pillar_blender COMMAND loader_test ${TEST_ASSETS}/test_pillar_blender.glb pillar)

  # Анимации (без GL): нодовая анимация + тайминг, скиннинг двух костей.
  # Ассеты: python3 tests/make_test_anim.py node|skin tests/test_anim_*.glb
  add_executable(animation_test tests/animation_test.cpp)
  target_link_libraries(animation_test PRIVATE viewer_lib)
  add_test(NAME animation_node COMMAND animation_test ${TEST_ASSETS}/test_anim_node.glb node)
  add_test(NAME animation_skin COMMAND animation_test ${TEST_ASSETS}/test_anim_skin.glb skin)

  # Режимы вида (IRenderMode): Unlit = ровное альбедо, Wireframe = только
  # рёбра, UnlitAo = SSAO-затенение в щели (пол+стена, относительные проверки).
  add_executable(view_modes_test tests/view_modes_test.cpp)
  target_link_libraries(view_modes_test PRIVATE viewer_lib)
  add_test(NAME view_modes_test COMMAND view_modes_test)

  # Сцена UV-развёртки (UvView): CPU-детектор проблем UV + offscreen-отрисовка
  # (фон-текстура, сетка, подсветка out/flipped) + шов ISceneView.
  add_executable(uv_view_test tests/uv_view_test.cpp)
  target_link_libraries(uv_view_test PRIVATE viewer_lib)
  add_test(NAME uv_view_test COMMAND uv_view_test ${TEST_ASSETS}/test_quad.glb)
endif()