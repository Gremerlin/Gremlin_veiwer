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
  src/font.cpp
  src/gl_panel.cpp
  src/gizmo.cpp
  src/glad.c
  src/goblin.cpp
  src/grid.cpp
  src/model.cpp
  src/renderer.cpp
  src/shader.cpp
  src/texture.cpp
)

target_include_directories(viewer_lib PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${STB_INCLUDE_DIR}
)

target_link_libraries(viewer_lib PUBLIC
  glfw
  glm::glm
  assimp::assimp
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

  add_executable(config_test tests/config_test.cpp)
  target_link_libraries(config_test PRIVATE viewer_lib)
  add_test(NAME config_test COMMAND config_test)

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
endif()