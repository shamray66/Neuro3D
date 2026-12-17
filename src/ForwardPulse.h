#pragma once

#include "NetworkGraph.h"
#include <algorithm>
#include <cmath>

// Замедленное воспроизведение уже вычисленного прямого прохода.
// Каждый из трёх переходов занимает секунду, затем подсвечивается выход.
struct ForwardPulse {
    static constexpr double duration = 3.6;
    bool active = false;
    bool loop = false;
    double start = 0.0;
    float time = 0.0f;

    void play(double now, bool repeat) {
        active = true;
        loop = repeat;
        start = now;
        time = 0;
    }

    void stop() { active = loop = false; }

    void tick(double now) {
        if (!active) return;
        const double elapsed = std::max(0.0, now - start);
        if (!loop && elapsed >= duration) {
            stop();
            return;
        }
        time = float(std::fmod(elapsed, duration));
    }

    float linkBrightness() const {
        if (!active) return 1.0f;
        const float fade = std::min(time, float(duration) - time);
        return 1.0f - 0.52f * std::clamp(fade / 0.22f, 0.0f, 1.0f);
    }

    float flash(std::size_t layer) const {
        if (!active) return 0;
        const float distance = std::abs(time - float(layer));
        return std::max(0.0f, 1.0f - distance / 0.38f);
    }

    // Небольшой сдвиг старта разводит соседние импульсы в плотном слое.
    // К моменту перехода на следующий слой все импульсы уже прибыли.
    float progress(const NetworkGraph::Link& link) const {
        if (!active) return -1;
        const float delay = 0.025f * float((link.from * 3 + link.to) % 8);
        return (time - float(link.layer) - delay) / (1.0f - delay);
    }
};

// Вклад источника в сумму принимающего нейрона до нелинейности.
// Берём истинный вес, даже если на экране отображается изменение веса.
inline double contribution(const NetworkGraph::Link& link, const Sample& point,
                           const Network::State& state) {
    double a = link.from == 0 ? point.x : point.y;
    if (link.layer == 1) a = state.h1[link.from];
    if (link.layer == 2) a = state.h2[link.from];
    return link.weight * a;
}

inline glm::vec3 signalPosition(const NetworkGraph::Link& link, float t) {
    // Цилиндр вытянут вдоль локальной оси Z от 0 до 1.
    return glm::vec3(link.model * glm::vec4(0, 0, t, 1));
}
