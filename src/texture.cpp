#include "texture.hpp"

#include <assimp/scene.h>  // aiTexture, aiTexel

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

GLuint load_texture_file(const std::string& path) {
    stbi_set_flip_vertically_on_load(1);  // v=0 снизу — конвенция Assimp/OpenGL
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

GLuint load_embedded_texture(const aiTexture* tex) {
    if (!tex) return 0;
    if (tex->mHeight == 0) {
        // Сжатая текстура: mWidth = размер байтов, pcData = PNG/JPG-файл.
        return load_texture_memory(reinterpret_cast<const unsigned char*>(tex->pcData),
                                   static_cast<int>(tex->mWidth));
    }
    // Несжатая: массив aiTexel (BGRA-порядок полей), строки идут сверху вниз.
    // Переворачиваем строки вручную — тот же эффект, что flip у stbi.
    std::vector<unsigned char> rgba(static_cast<size_t>(tex->mWidth) * tex->mHeight * 4);
    for (unsigned y = 0; y < tex->mHeight; ++y) {
        const unsigned src_y = tex->mHeight - 1 - y;
        for (unsigned x = 0; x < tex->mWidth; ++x) {
            const aiTexel& t = tex->pcData[src_y * tex->mWidth + x];
            const size_t dst = (static_cast<size_t>(y) * tex->mWidth + x) * 4;
            rgba[dst + 0] = t.r;
            rgba[dst + 1] = t.g;
            rgba[dst + 2] = t.b;
            rgba[dst + 3] = t.a;
        }
    }
    return upload_rgba_texture(static_cast<int>(tex->mWidth), static_cast<int>(tex->mHeight), 4, rgba.data());
}