#include "Network.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>

namespace {
double uniform(std::mt19937& rng, double radius) {
    // Собственное преобразование целого числа в [-radius, radius].
    const double u = static_cast<double>(rng()) / std::mt19937::max();
    return radius * (2.0 * u - 1.0);
}

double sigmoid(double z) {
    const double e = std::exp(-std::abs(z));
    return z >= 0.0 ? 1.0 / (1.0 + e) : e / (1.0 + e);
}

void checkData(const Dataset& data) {
    if (data.empty()) throw std::invalid_argument("Empty dataset");
}
}

Dataset makeDataset(Task task, std::size_t count, std::uint32_t seed) {
    Dataset data;
    data.reserve(count);
    std::mt19937 rng(seed);
    for (std::size_t i = 0; i < count; ++i) {
        const double x = uniform(rng, 1.0);
        const double y = uniform(rng, 1.0);
        const bool positive = task == Task::Linear ? x + y >= 0.0
                                                   : (x > 0) != (y > 0);
        data.push_back({x, y, static_cast<int>(positive)});
    }
    return data;
}

Network::Network(std::uint32_t seed) {
    std::mt19937 rng(seed);
    // Инициализация Ксавье. Смещения изначально нулевые.
    const double r1 = std::sqrt(6.0 / (2 + H));
    const double r2 = std::sqrt(6.0 / (H + H));
    const double r3 = std::sqrt(6.0 / (H + 1));
    for (auto& row : params.w1)
        for (double& w : row) w = uniform(rng, r1);
    for (auto& row : params.w2)
        for (double& w : row) w = uniform(rng, r2);
    for (double& w : params.w3) w = uniform(rng, r3);
}

Network::State Network::forward(double x, double y) const {
    State s{};
    for (std::size_t i = 0; i < H; ++i) {
        const auto& w = params.w1[i];
        s.h1[i] = std::tanh(w[0] * x + w[1] * y + params.b1[i]);
    }
    for (std::size_t j = 0; j < H; ++j) {
        double z = params.b2[j];
        for (std::size_t i = 0; i < H; ++i)
            z += params.w2[j][i] * s.h1[i];
        s.h2[j] = std::tanh(z);
    }
    s.logit = params.b3;
    for (std::size_t j = 0; j < H; ++j)
        s.logit += params.w3[j] * s.h2[j];
    s.p = sigmoid(s.logit);
    return s;
}

Metrics Network::evaluate(const Dataset& data) const {
    checkData(data);
    double loss = 0.0;
    std::size_t correct = 0;
    for (const Sample& point : data) {
        const State s = forward(point.x, point.y);
        // BCE через логит сохраняет точность при p, близкой к 0 или 1.
        const double z = s.logit;
        loss += std::max(z, 0.0) - point.label * z + std::log1p(std::exp(-std::abs(z)));
        if (static_cast<int>(s.p >= 0.5) == point.label) ++correct;
    }
    const double n = static_cast<double>(data.size());
    return {loss / n, static_cast<double>(correct) / n};
}

Network::Parameters Network::gradient(const Dataset& data) const {
    checkData(data);
    Parameters g{};
    const double scale = 1.0 / static_cast<double>(data.size());
    for (const Sample& point : data) {
        const State s = forward(point.x, point.y);
        // Сигмоида и BCE дают производную p - label по логиту.
        const double d3 = (s.p - point.label) * scale;
        g.b3 += d3;
        Hidden fromSecond{};
        for (std::size_t j = 0; j < H; ++j) {
            g.w3[j] += d3 * s.h2[j];
            const double d2 = d3 * params.w3[j] * (1.0 - s.h2[j] * s.h2[j]);
            g.b2[j] += d2;
            for (std::size_t i = 0; i < H; ++i) {
                g.w2[j][i] += d2 * s.h1[i];
                fromSecond[i] += d2 * params.w2[j][i];
            }
        }
        for (std::size_t i = 0; i < H; ++i) {
            const double d1 = fromSecond[i] * (1.0 - s.h1[i] * s.h1[i]);
            g.b1[i] += d1;
            g.w1[i][0] += d1 * point.x;
            g.w1[i][1] += d1 * point.y;
        }
    }
    return g;
}

void Network::trainEpoch(const Dataset& data, double learningRate) {
    if (!std::isfinite(learningRate) || learningRate <= 0.0)
        throw std::invalid_argument("Invalid learning rate");
    // Обновляем параметры только после вычисления всего градиента.
    const Parameters g = gradient(data);
    for (std::size_t i = 0; i < H; ++i) {
        for (std::size_t k = 0; k < 2; ++k)
            params.w1[i][k] -= learningRate * g.w1[i][k];
        params.b1[i] -= learningRate * g.b1[i];
        for (std::size_t k = 0; k < H; ++k)
            params.w2[i][k] -= learningRate * g.w2[i][k];
        params.b2[i] -= learningRate * g.b2[i];
        params.w3[i] -= learningRate * g.w3[i];
    }
    params.b3 -= learningRate * g.b3;
}

std::vector<double> Network::surface(std::size_t side, bool parallel) const {
    if (side < 2 || side > std::numeric_limits<std::size_t>::max() / side)
        throw std::invalid_argument("Invalid grid size");
    std::vector<double> p(side * side);
    const double step = 2.0 / static_cast<double>(side - 1);
    auto computeRow = [&](std::size_t row) {
        const double y = -1.0 + step * static_cast<double>(row);
        for (std::size_t col = 0; col < side; ++col) {
            const double x = -1.0 + step * static_cast<double>(col);
            p[row * side + col] = forward(x, y).p;
        }
    };
    // Потоки только читают веса. Каждая строка имеет свой диапазон в p.
#ifdef _OPENMP
    if (parallel && side >= 50) {
        const auto rows = static_cast<std::int64_t>(side);
        #pragma omp parallel for schedule(static) num_threads(4)
        for (std::int64_t row = 0; row < rows; ++row)
            computeRow(static_cast<std::size_t>(row));
        return p;
    }
#else
    (void)parallel;
#endif
    for (std::size_t row = 0; row < side; ++row) computeRow(row);
    return p;
}
