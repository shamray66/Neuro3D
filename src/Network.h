#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct Sample {
    double x, y;
    int label;
};
using Dataset = std::vector<Sample>;
enum class Task { Linear, Xor };
Dataset makeDataset(Task task, std::size_t count, std::uint32_t seed);

struct Metrics {
    double loss;      // Средняя бинарная кросс-энтропия
    double accuracy;  // Доля верных ответов от 0 до 1
};

class Network {
public:
#ifdef NEURO_BENCH
    static constexpr std::size_t H = NEURO_BENCH; // Только в отдельном эксперименте.
#else
    static constexpr std::size_t H = 8;
#endif
    using Hidden = std::array<double, H>;

    struct Parameters {
        // w[номер принимающего нейрона][номер входа]
        std::array<std::array<double, 2>, H> w1{};
        Hidden b1{};
        std::array<Hidden, H> w2{};
        Hidden b2{};
        Hidden w3{};
        double b3 = 0.0;
    };

    struct State {
        Hidden h1, h2;
        double logit;  // Взвешенная сумма перед сигмоидой
        double p;      // Оценка P(класс 1 | x, y)
    };

    explicit Network(std::uint32_t seed);
    explicit Network(const Parameters& values) : params(values) {}
    const Parameters& weights() const { return params; }
    State forward(double x, double y) const;
    Metrics evaluate(const Dataset& data) const;
    Parameters gradient(const Dataset& data) const;
    void trainEpoch(const Dataset& data, double learningRate);
    // p[row * side + col], от (-1, -1) до (1, 1)
    std::vector<double> surface(std::size_t side, bool parallel = true) const;

private:
    Parameters params;
};
