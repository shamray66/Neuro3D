#pragma once

#include "Geometry.h"
#include "Network.h"
#include <array>
#include <cstddef>
#include <stdexcept>
#include <vector>

// Индексы слоёв от входа к выходу. Один элемент массива соответствует целому слою.
struct NetworkGraph {
    using Layer = std::vector<Sphere>;
    struct Link {
        std::size_t layer; // Из слоя layer в следующий слой.
        std::size_t from, to;
        glm::mat4 model;
        double weight = 0;
        double shown = 0; // Значение для цвета, радиуса и фильтра H.
        glm::vec3 color{0};
    };
    std::array<Layer, 4> layers;
    std::vector<Link> links;

    std::size_t nodeCount() const {
        std::size_t count = 0;
        for (const auto& layer : layers) count += layer.size();
        return count;
    }
};

inline float baseRadius(std::size_t layer) {
    if (layer == 0) return 0.185f;
    if (layer == 3) return 0.205f;
    return 0.143f;
}

inline NetworkGraph makeGraph(bool spatial) {
    NetworkGraph graph;
    auto& layers = graph.layers;
    const glm::vec3 orange(1.0f, 0.49f, 0.15f);
    layers[0].push_back({{-2.70f,  0.55f, 0}, baseRadius(0), orange});
    layers[0].push_back({{-2.70f, -0.55f, 0}, baseRadius(0), orange});
    layers[3].push_back({{2.70f, 0, 0}, baseRadius(3), {0.11f, 0.95f, 0.70f}});

    for (std::size_t layer = 1; layer <= 2; ++layer) {
        const float x = layer == 1 ? -1.02f : 1.02f;
        const glm::vec3 color = layer == 1 ? glm::vec3(0.10f, 0.69f, 1.0f)
                                           : glm::vec3(0.66f, 0.47f, 1.0f);
        const float mid = 0.5f * float(Network::H - 1);
        for (std::size_t i = 0; i < Network::H; ++i) {
            glm::vec3 center(x, (mid - float(i)) * 0.46f, 0.0f);
            if (spatial) {
                // Две колонки по глубине со сдвигом по X, чтобы они различались и спереди.
                const float side = i % 2 == 0 ? -1.0f : 1.0f;
                const float middleRow = 0.5f * float((Network::H - 1) / 2);
                center.x += side * 0.29f;
                center.y = (middleRow - float(i / 2)) * 0.86f - side * 0.10f;
                center.z = side * 0.56f;
            }
            layers[layer].push_back({center, baseRadius(layer), color});
        }
    }
    // Каждой паре нейронов соседних слоёв соответствует ровно один вес.
    // Порядок обхода повторяет матрицу весов w[to][from].
    for (std::size_t layer = 0; layer + 1 < layers.size(); ++layer) {
        const auto& source = layers[layer];
        const auto& destination = layers[layer + 1];
        for (std::size_t to = 0; to < destination.size(); ++to) {
            for (std::size_t from = 0; from < source.size(); ++from) {
                glm::mat4 model(1.0f);
                if (!linkModel(source[from], destination[to], 0.008f, model))
                    throw std::runtime_error("Invalid neuron spacing");
                graph.links.push_back({layer, from, to, model});
            }
        }
    }
    return graph;
}

// У каждого ребра есть единственный соответствующий параметр полносвязного слоя.
inline double linkWeight(const Network::Parameters& p, const NetworkGraph::Link& link) {
    if (link.layer == 0) return p.w1[link.to][link.from];
    if (link.layer == 1) return p.w2[link.to][link.from];
    return p.w3[link.from];
}

// Масштаб одинаков для всех эпох. Даже большие веса дают ограниченный радиус.
inline float weightStrength(double weight) {
    const double magnitude = std::abs(weight);
    return static_cast<float>(magnitude / (1.0 + magnitude));
}

// Если переданы начальные параметры, рисуем разность весов с эпохой 0.
inline void updateWeights(NetworkGraph& graph, const Network::Parameters& p,
                          const Network::Parameters* initial = nullptr) {
    for (auto& link : graph.links) {
        link.weight = linkWeight(p, link);
        link.shown = initial ? link.weight - linkWeight(*initial, link) : link.weight;
        float radius;
        if (initial) {
            // Фиксированный масштаб. Малые изменения видны уже в начале обучения.
            const float amount = float(std::abs(link.shown));
            const float strength = amount / (0.65f + amount);
            radius = 0.0045f + 0.038f * strength;
            const glm::vec3 mint(0.10f, 1.0f, 0.74f), amber(1.0f, 0.48f, 0.09f);
            const glm::vec3 dim(0.21f, 0.31f, 0.46f);
            link.color = glm::mix(dim, link.shown > 0 ? mint : amber,
                                  glm::smoothstep(0.0f, 0.55f, strength));
        } else {
            const float strength = weightStrength(link.weight);
            radius = 0.0045f + 0.024f * strength;
            const glm::vec3 positive(0.11f, 0.88f, 1.0f);
            const glm::vec3 negative(1.0f, 0.36f, 0.20f);
            const glm::vec3 signColor = link.weight > 0 ? positive : negative;
            link.color = glm::mix(glm::vec3(0.19f), signColor, std::sqrt(strength));
        }
        const Sphere& a = graph.layers[link.layer][link.from];
        const Sphere& b = graph.layers[link.layer + 1][link.to];
        if (!linkModel(a, b, radius, link.model))
            throw std::runtime_error("Invalid radius for network link");
    }
}

// Входы и tanh лежат в [-1, 1], выход сигмоиды уже лежит в [0, 1].
inline float neuronLevel(const Sample& point, const Network::State& state,
                         std::size_t layer, std::size_t index) {
    if (layer == 3) return static_cast<float>(state.p);
    double value = 0.0;
    if (layer == 0) value = index == 0 ? point.x : point.y;
    if (layer == 1) value = state.h1[index];
    if (layer == 2) value = state.h2[index];
    return static_cast<float>((value + 1.0) * 0.5);
}

// Сначала меняем размеры сфер, затем заново стыкуем с ними цилиндры.
// Радиус всегда вычисляется от исходного, без накопления масштаба за кадры.
inline void updateGraph(NetworkGraph& graph, const Network& net, const Sample& point,
                        const Network::State& state, const Network* initial) {
    for (std::size_t k = 0; k < graph.layers.size(); ++k) {
        auto& layer = graph.layers[k];
        for (std::size_t i = 0; i < layer.size(); ++i) {
            const float level = neuronLevel(point, state, k, i);
            const float scale = initial ? 0.58f + 0.85f * level : 1.0f;
            layer[i].radius = baseRadius(k) * scale;
        }
    }
    updateWeights(graph, net.weights(), initial ? &initial->weights() : nullptr);
}
