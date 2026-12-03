#pragma once

#include <glad/glad.h>

#include <string>

struct aiTexture;  // тип Assimp; полное определение нужно только в texture.cpp

// ---------------------------------------------------------------------------
// Загрузка текстур в видеопамять (библиотека stb_image).
//
// Важная конвенция (проверено эмпирически, tests/uv_probe.cpp):
// Assimp нормализует UV всех форматов к OpenGL-конвенции — v=0 у НИЖНЕГО
// края картинки. Поэтому изображения грузятся перевёрнутыми по вертикали
// (stbi_set_flip_vertically_on_load(1)), иначе текстуры «вверх ногами».
//
// Все функции возвращают GL-идентификатор текстуры (0 = не удалось).
// Владение: вызывающая сторона хранит id и удаляет glDeleteTextures.
// ---------------------------------------------------------------------------

// Загрузить сырые пиксели (n = 1/3/4 канала) как RGBA-текстуру с мипмапами.
GLuint upload_rgba_texture(int w, int h, int n, const unsigned char* data);

// Загрузить изображение с диска (PNG/JPG/... — всё, что понимает stb).
GLuint load_texture_file(const std::string& path);

// Загрузить изображение из памяти (например, embedded-текстура GLB).
GLuint load_texture_memory(const unsigned char* data, int size);

// Загрузить текстуру Assimp: сжатую (mHeight==0, PNG/JPG-байты) или
// несжатую (массив aiTexel, строки переворачиваются вручную).
GLuint load_embedded_texture(const aiTexture* tex);