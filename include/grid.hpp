#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>

class Grid {
public:
    GLuint vao = 0;
    GLuint vbo = 0;
    GLsizei vertex_count = 0;

    void build(float half_extent = 10.0f, int divisions = 20) {
        destroy();
        std::vector<glm::vec3> lines;
        lines.reserve(static_cast<size_t>((divisions + 1) * 4));
        const float step = (half_extent * 2.0f) / static_cast<float>(divisions);
        for (int i = 0; i <= divisions; ++i) {
            const float t = -half_extent + step * static_cast<float>(i);
            lines.emplace_back(t, -half_extent, 0.0f);
            lines.emplace_back(t, half_extent, 0.0f);
            lines.emplace_back(-half_extent, t, 0.0f);
            lines.emplace_back(half_extent, t, 0.0f);
        }
        vertex_count = static_cast<GLsizei>(lines.size());
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, lines.size() * sizeof(glm::vec3), lines.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
        glBindVertexArray(0);
    }

    void draw() const {
        glBindVertexArray(vao);
        glDrawArrays(GL_LINES, 0, vertex_count);
        glBindVertexArray(0);
    }

    void destroy() {
        if (vbo) glDeleteBuffers(1, &vbo);
        if (vao) glDeleteVertexArrays(1, &vao);
        vao = vbo = 0;
    }
};
