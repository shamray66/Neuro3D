#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

// Камера смотрит на target. Углы хранятся в градусах, ось Y направлена вверх.
struct OrbitCamera {
    glm::vec3 target{0.0f};
    float distance = 5.3f;
    float yaw = 0.0f;
    float pitch = 0.0f;

    // Единичное направление от центра вращения к камере.
    glm::vec3 outward() const {
        const float a = glm::radians(yaw);
        const float b = glm::radians(pitch);
        return {std::cos(b) * std::sin(a), std::sin(b), std::cos(b) * std::cos(a)};
    }

    glm::vec3 eye() const {
        return target + distance * outward();
    }

    glm::mat4 view() const {
        return glm::lookAt(eye(), target, glm::vec3(0, 1, 0));
    }

    // В узком окне расширяем вертикальный угол, чтобы боковые сферы оставались в кадре.
    static float halfHeight(float aspect) {
        return std::tan(glm::radians(22.5f)) * std::max(1.0f, 1.5f / aspect);
    }

    static glm::mat4 projection(float aspect) {
        const float fov = 2.0f * std::atan(halfHeight(aspect));
        return glm::perspective(fov, aspect, 0.1f, 100.0f);
    }

    void orbit(float dx, float dy) {
        yaw = std::remainder(yaw - 0.35f * dx, 360.0f);
        // В точке ±90° направление взгляда и вертикаль совпали бы.
        pitch = std::clamp(pitch + 0.35f * dy, -89.0f, 89.0f);
    }

    void pan(float dx, float dy, float aspect, float windowHeight) {
        const glm::vec3 back = outward();
        const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0, 1, 0), back));
        const glm::vec3 up = glm::cross(back, right);
        // Размер одного шага курсора на плоскости через target.
        const float scale = 2.0f * distance * halfHeight(aspect) / windowHeight;
        target += scale * (-dx * right + dy * up);
    }

    void zoom(float ticks) {
        distance = std::clamp(distance * std::pow(0.90f, ticks), 2.4f, 15.0f);
    }
};
