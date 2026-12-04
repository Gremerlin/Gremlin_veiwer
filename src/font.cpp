#include "font.hpp"

#include <cstring>
#include <vector>

namespace font5x7 {

const unsigned char* glyph_rows(char ch) {
    // Каждый символ — 7 строк по 5 бит. Пример: 0x0E = 01110 — три пикселя
    // посередине. Бит (1 << (4 - c)) соответствует столбцу c слева направо.
    static const unsigned char G0[7] = {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E};
    static const unsigned char G1[7] = {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E};
    static const unsigned char G2[7] = {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F};
    static const unsigned char G3[7] = {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E};
    static const unsigned char G4[7] = {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02};
    static const unsigned char G5[7] = {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E};
    static const unsigned char G6[7] = {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E};
    static const unsigned char G7[7] = {0x1F,0x01,0x02,0x04,0x08,0x08,0x08};
    static const unsigned char G8[7] = {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E};
    static const unsigned char G9[7] = {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C};
    static const unsigned char DOT[7] = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const unsigned char F[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10};
    static const unsigned char I[7] = {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E};
    static const unsigned char L[7] = {0x10,0x10,0x10,0x10,0x10,0x10,0x1F};
    static const unsigned char E[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F};
    static const unsigned char N[7] = {0x11,0x19,0x15,0x13,0x11,0x11,0x11};
    static const unsigned char S[7] = {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E};
    static const unsigned char M[7] = {0x11,0x1B,0x15,0x15,0x11,0x11,0x11};
    static const unsigned char X[7] = {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11};
    static const unsigned char Y[7] = {0x11,0x11,0x0A,0x04,0x04,0x04,0x04};
    static const unsigned char Z[7] = {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F};
    static const unsigned char PLUS[7] = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
    static const unsigned char MINUS[7] = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    // Полный заглавный алфавит — для подписей панели анимаций и имён клипов.
    static const unsigned char A[7] = {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11};
    static const unsigned char B[7] = {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E};
    static const unsigned char C[7] = {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E};
    static const unsigned char D[7] = {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E};
    static const unsigned char G[7] = {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F};
    static const unsigned char H[7] = {0x11,0x11,0x11,0x1F,0x11,0x11,0x11};
    static const unsigned char J[7] = {0x07,0x02,0x02,0x02,0x02,0x12,0x0C};
    static const unsigned char K[7] = {0x11,0x12,0x14,0x18,0x14,0x12,0x11};
    static const unsigned char O[7] = {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E};
    static const unsigned char PL[7] = {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10};
    static const unsigned char Q[7] = {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D};
    static const unsigned char R[7] = {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11};
    static const unsigned char T[7] = {0x1F,0x04,0x04,0x04,0x04,0x04,0x04};
    static const unsigned char U[7] = {0x11,0x11,0x11,0x11,0x11,0x11,0x0E};
    static const unsigned char V[7] = {0x11,0x11,0x11,0x11,0x11,0x0A,0x04};
    static const unsigned char W[7] = {0x11,0x11,0x11,0x15,0x15,0x1B,0x11};
    static const unsigned char SLASH[7] = {0x01,0x01,0x02,0x04,0x08,0x10,0x10};
    static const unsigned char BLANK[7] = {0,0,0,0,0,0,0};
    switch (ch) {
        case '0': return G0; case '1': return G1; case '2': return G2;
        case '3': return G3; case '4': return G4; case '5': return G5;
        case '6': return G6; case '7': return G7; case '8': return G8;
        case '9': return G9; case '.': return DOT;
        case 'F': return F; case 'I': return I; case 'L': return L;
        case 'E': return E; case 'N': return N; case 'S': return S;
        case 'M': return M; case 'X': return X; case 'Y': return Y;
        case 'Z': return Z; case '+': return PLUS; case '-': return MINUS;
        case 'A': return A; case 'B': return B; case 'C': return C;
        case 'D': return D; case 'G': return G; case 'H': return H;
        case 'J': return J; case 'K': return K; case 'O': return O;
        case 'P': return PL; case 'Q': return Q; case 'R': return R;
        case 'T': return T; case 'U': return U; case 'V': return V;
        case 'W': return W; case '/': return SLASH;
        default: return BLANK;
    }
}

GLuint make_text_texture(const char* text, const glm::vec3& color, int scale,
                         int& out_w, int& out_h) {
    // Размер текстуры: на символ 6 пикселей ширины (5 + 1 зазор) и 9 высоты
    // (7 + по 1 сверху/снизу), всё умножается на scale.
    const int n = static_cast<int>(std::strlen(text));
    const int W = n * 6 * scale;
    const int H = 9 * scale;
    std::vector<unsigned char> px(static_cast<size_t>(W) * H * 4, 0);  // RGBA, фон прозрачный

    // Рисуем каждый символ: проходим по битам маски и «раздуваем» каждый
    // установленный бит в квадрат scale×scale пикселей нужного цвета.
    for (int g = 0; g < n; ++g) {
        const unsigned char* rows = glyph_rows(text[g]);
        const int gx = g * 6 * scale + scale / 2;
        const int gy = scale;
        for (int r = 0; r < 7; ++r) {
            for (int c = 0; c < 5; ++c) {
                if (!(rows[r] & (1 << (4 - c)))) continue;
                for (int dy = 0; dy < scale; ++dy) {
                    for (int dx = 0; dx < scale; ++dx) {
                        const size_t i = (static_cast<size_t>(gy + r * scale + dy) * W +
                                          (gx + c * scale + dx)) * 4;
                        px[i + 0] = static_cast<unsigned char>(color.r * 255.0f);
                        px[i + 1] = static_cast<unsigned char>(color.g * 255.0f);
                        px[i + 2] = static_cast<unsigned char>(color.b * 255.0f);
                        px[i + 3] = 255;
                    }
                }
            }
        }
    }

    // Загружаем картинку в видеопамять. CLAMP_TO_EDGE — чтобы края текста
    // не «заворачивались» при линейной фильтрации.
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    out_w = W;
    out_h = H;
    return tex;
}

}  // namespace font5x7