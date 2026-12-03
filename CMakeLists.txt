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

add_executable(model-viewer
  src/main.cpp
  src/glad.c
)

target_include_directories(model-viewer PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${STB_INCLUDE_DIR}
)

target_link_libraries(model-viewer PRIVATE
  glfw
  glm::glm
  assimp::assimp
)

if(UNIX AND NOT APPLE)
  target_link_libraries(model-viewer PRIVATE dl)
endif()

target_compile_definitions(model-viewer PRIVATE GLFW_INCLUDE_NONE)
