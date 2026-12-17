#pragma once

#include "Geometry.h"
#include "Network.h"
#include <algorithm>
#include <stdexcept>

// В локальных координатах каждая вершина хранит (x, y, p), где p = NN(x,y).
struct Surface {
    unsigned side = 0;
    MeshData mesh;

    void resize(unsigned n) {
        if (n != 25 && n != 50 && n != 100) throw std::invalid_argument("Invalid grid size");
        side = n;
        mesh.vertices.resize(n * n);
        mesh.indices.clear();
        mesh.indices.reserve(6 * (n - 1) * (n - 1));
        for (unsigned row = 0; row + 1 < n; ++row) {
            for (unsigned col = 0; col + 1 < n; ++col) {
                const unsigned a = row * n + col;
                const unsigned b = a + 1;
                const unsigned c = a + n;
                const unsigned d = c + 1;
                mesh.indices.insert(mesh.indices.end(), {a, b, c, b, d, c});
            }
        }
    }

    void update(const Network& net, bool parallel = true) {
        if (side == 0) throw std::logic_error("Call resize before update");
        const auto p = net.surface(side, parallel);
        const float h = 2.0f / float(side - 1);
        for (unsigned row = 0; row < side; ++row) {
            for (unsigned col = 0; col < side; ++col) {
                const unsigned i = row * side + col;
                const unsigned left = col > 0 ? i - 1 : i;
                const unsigned right = col + 1 < side ? i + 1 : i;
                const unsigned down = row > 0 ? i - side : i;
                const unsigned up = row + 1 < side ? i + side : i;
                // Внутри сетки берём две соседние точки, на краях — одностороннюю разность.
                const float dx = float(p[right] - p[left]) / (h * float(right - left));
                const float dy = float(p[up] - p[down]) / (h * float((up - down) / side));
                auto& v = mesh.vertices[i];
                v.position = {float(col) * h - 1, float(row) * h - 1, float(p[i])};
                v.normal = glm::normalize(glm::vec3(-dx, -dy, 1));
            }
        }
    }

    // Та же линейная интерполяция, что на двух треугольниках каждой ячейки.
    // Особенно важна на крутом склоне, где NN(x,y) может отличаться от высоты сетки.
    float heightAt(float x, float y) const {
        if (side == 0) throw std::logic_error("Surface not initialized");
        const float u = (std::clamp(x, -1.0f, 1.0f) + 1) * 0.5f * float(side - 1);
        const float v = (std::clamp(y, -1.0f, 1.0f) + 1) * 0.5f * float(side - 1);
        const unsigned col = std::min(static_cast<unsigned>(u), side - 2);
        const unsigned row = std::min(static_cast<unsigned>(v), side - 2);
        const unsigned i = row * side + col;
        const float a = mesh.vertices[i].position.z;
        const float b = mesh.vertices[i + 1].position.z;
        const float c = mesh.vertices[i + side].position.z;
        const float d = mesh.vertices[i + side + 1].position.z;
        const float s = u - float(col), t = v - float(row);
        if (s + t <= 1) return a + s * (b - a) + t * (c - a);
        return d + (1 - s) * (c - d) + (1 - t) * (b - d);
    }

    // В сцене вертикальна ось Y. Центрируем высоты вокруг порога p = 0,5.
    static glm::mat4 model() {
        return glm::mat4({1.9f, 0, 0, 0}, {0, 0, -1.9f, 0},
                         {0, 1.30f, 0, 0}, {0, -0.65f, 0, 1});
    }
};
