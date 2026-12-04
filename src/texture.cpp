#include "texture.hpp"

#include <vector>

// STB_IMAGE_IMPLEMENTATION: stb — header-only библиотека; ровно один .cpp
// должен определить этот макрос, чтобы сгенерировать реализацию функций.
// Раньше он жил в model.hpp и попадал в каждую единицу трансляции — теперь
// реализация одна на всю программу (и тесты линкуют её из viewer_lib).
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

GLuint upload_rgba_texture(int w, int h, int n, const unsigned char* data) {
    GLenum format = GL_RGB;
    if (n == 1) format = GL_RED;
    else if (n == 3) format = GL_RGB;
    else if (n == 4) format = GL_RGBA;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);  // строки пикселей без выравнивания
    glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);  // уменьшенные копии для далёких поверхностей
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return tex;
}

GLuint upload_rgba_flipped(int w, int h, const unsigned char* data) {
    // Контракт SceneData: сырые RGBA идут строками сверху вниз, а OpenGL
    // ждёт первую строку снизу (v=0). Переворачиваем порядок строк.
    const size_t row = static_cast<size_t>(w) * 4;
    std::vector<unsigned char> flipped(row * static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) {
        const unsigned char* src = data + static_cast<size_t>(h - 1 - y) * row;
        unsigned char* dst = flipped.data() + static_cast<size_t>(y) * row;
        for (size_t i = 0; i < row; ++i) dst[i] = src[i];
    }
    return upload_rgba_texture(w, h, 4, flipped.data());
}

GLuint load_texture_file(const std::string& path) {
    stbi_set_flip_vertically_on_load(1);  // v=0 снизу — конвенция OpenGL
    int w = 0, h = 0, n = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 0);
    if (!data) return 0;
    GLuint tex = upload_rgba_texture(w, h, n, data);
    stbi_image_free(data);
    return tex;
}

GLuint load_texture_memory(const unsigned char* data, int size) {
    stbi_set_flip_vertically_on_load(1);
    int w = 0, h = 0, n = 0;
    unsigned char* pixels = stbi_load_from_memory(data, size, &w, &h, &n, 0);
    if (!pixels) return 0;
    GLuint tex = upload_rgba_texture(w, h, n, pixels);
    stbi_image_free(pixels);
    return tex;
}
