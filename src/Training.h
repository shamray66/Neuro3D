#pragma once

#include "Network.h"
#include <algorithm>
#include <array>

// Часы передаём снаружи, чтобы управление обучением можно было проверить без OpenGL.
struct Training {
    static constexpr int limit = 800;
    static constexpr double rate = 0.3;
    const Dataset data = makeDataset(Task::Xor, 512, 2026);
    Network net{42};
    Metrics metrics = net.evaluate(data);
    int epoch = 0;
    bool running = false;
    void (*onProgress)(int, const Metrics&) = nullptr;

    // Четыре контрольные точки XOR. В обучение они отдельно не добавляются.
    const std::array<Sample, 4> probes{{
        {-0.6, 0.6, 1}, {0.6, 0.6, 0}, {0.6, -0.6, 1}, {-0.6, -0.6, 0}
    }};
    int selected = 0;

    const Sample& probe() const { return probes[selected]; }
    void select(int delta) {
        const int n = static_cast<int>(probes.size());
        selected = (selected + delta % n + n) % n;
    }

    int speed = 20; // Целевая скорость в эпохах в секунду.
    void reset() {
        running = false;
        net = Network(42);
        epoch = 0;
        metrics = net.evaluate(data);
        if (onProgress) onProgress(0, metrics);
        pending = 0.0;
    }

    void toggle(double now) {
        running = !running && epoch < limit;
        lastTime = now;
        pending = 0.0;
    }

    void step() {
        running = false;
        advance(1);
    }

    void tick(double now) {
        if (!running) return;
        // Не пытаемся наверстать долгую паузу окна за один кадр.
        const double elapsed = std::clamp(now - lastTime, 0.0, 0.1);
        lastTime = now;
        pending += elapsed * speed;
        const int steps = static_cast<int>(pending);
        pending -= steps;
        if (steps > 0) advance(steps);
    }

private:
    double pending = 0.0;
    double lastTime = 0.0;

    void advance(int count) {
        const int stop = std::min(epoch + count, limit);
        while (epoch < stop) {
            net.trainEpoch(data, rate);
            ++epoch;
            // За один кадр может пройти несколько эпох, включая границу сотни.
            if (epoch == stop || epoch % 100 == 0) metrics = net.evaluate(data);
            if (epoch % 100 == 0 && onProgress) onProgress(epoch, metrics);
        }
        if (epoch == limit) running = false;
    }
};
