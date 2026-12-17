#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <vector>

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
};

struct Sphere {
    glm::vec3 center;
    float radius;
    glm::vec3 color;

    glm::mat4 model() const {
        const auto translation = glm::translate(glm::mat4(1.0f), center);
        return glm::scale(translation, glm::vec3(radius));
    }
};

// У единичной сферы с центром в начале координат нормаль совпадает с позицией.
inline MeshData makeSphere() {
    MeshData mesh;
    auto& indices = mesh.indices;
    auto addPoint = [&](glm::vec3 p) { mesh.vertices.push_back({p, p}); };
    constexpr unsigned rings = 32, sectors = 48;
    addPoint({0, 1, 0});
    for (unsigned i = 1; i < rings; ++i) {
        const float theta = glm::pi<float>() * float(i) / rings;
        const float radius = std::sin(theta);
        for (unsigned j = 0; j < sectors; ++j) {
            const float phi = glm::two_pi<float>() * float(j) / sectors;
            addPoint({radius * std::cos(phi), std::cos(theta), radius * std::sin(phi)});
        }
    }
    const auto bottom = static_cast<unsigned>(mesh.vertices.size());
    addPoint({0, -1, 0});

    // Полюса соединяем веером, между соседними кольцами строим по два треугольника на ячейку.
    for (unsigned j = 0; j < sectors; ++j) {
        const unsigned next = (j + 1) % sectors;
        indices.insert(indices.end(), {0, 1 + next, 1 + j});
        for (unsigned i = 0; i < rings - 2; ++i) {
            const unsigned a = 1 + i * sectors + j;
            const unsigned b = 1 + i * sectors + next;
            indices.insert(indices.end(), {a, b, a + sectors, b, b + sectors, a + sectors});
        }
        const unsigned last = bottom - sectors;
        indices.insert(indices.end(), {last + j, last + next, bottom});
    }
    return mesh;
}

// Боковая поверхность единичного цилиндра вдоль оси Z от z = 0 до z = 1.
// Оба торца находятся внутри сфер. Крышки не требуются.
inline MeshData makeCylinder() {
    MeshData mesh;
    constexpr unsigned sectors = 24;
    for (unsigned j = 0; j < sectors; ++j) {
        const float phi = glm::two_pi<float>() * float(j) / sectors;
        const glm::vec3 normal(std::cos(phi), std::sin(phi), 0.0f);
        mesh.vertices.push_back({normal, normal});
        mesh.vertices.push_back({normal + glm::vec3(0, 0, 1), normal});

        const unsigned a = 2 * j;
        const unsigned b = 2 * ((j + 1) % sectors);
        mesh.indices.insert(mesh.indices.end(), {a, b, a + 1, b, b + 1, a + 1});
    }
    return mesh;
}

// Переносим и масштабируем единичный цилиндр между двумя сферами.
// Возвращаем false, если между сферами нет места для такой связи.
inline bool linkModel(const Sphere& a, const Sphere& b, float radius, glm::mat4& model) {
    const glm::vec3 delta = b.center - a.center;
    const float distance = glm::length(delta);
    if (radius <= 0 || radius >= a.radius || radius >= b.radius ||
        distance <= a.radius + b.radius) return false;

    const glm::vec3 z = delta / distance;
    // Запасная ось помогает избежать нулевого векторного произведения у вертикальных связей.
    const glm::vec3 helper = std::abs(z.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 x = glm::normalize(glm::cross(helper, z));
    const glm::vec3 y = glm::cross(z, x);

    // По теореме Пифагора находим плоскость пересечения цилиндра со сферой.
    // Небольшой запас прячет стык внутри полигональной оболочки.
    const float start = 0.98f * std::sqrt(a.radius * a.radius - radius * radius);
    const float end = 0.98f * std::sqrt(b.radius * b.radius - radius * radius);
    const float length = distance - start - end;

    // Столбцы матрицы задают три локальные оси и положение нижнего торца.
    model[0] = glm::vec4(radius * x, 0);
    model[1] = glm::vec4(radius * y, 0);
    model[2] = glm::vec4(length * z, 0);
    model[3] = glm::vec4(a.center + start * z, 1);
    return true;
}
