// Отдельная проверка геометрии, контекст OpenGL не требуется.
#include "NetworkGraph.h"
#include "ForwardPulse.h"
#include "Training.h"
#include "Surface.h"
#include <vector>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void checkTriangles(const MeshData& mesh) {
    require(mesh.vertices.size() == 48 && mesh.indices.size() == 144, "Cylinder size");
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const Vertex& a = mesh.vertices.at(mesh.indices[i]);
        const Vertex& b = mesh.vertices.at(mesh.indices[i + 1]);
        const Vertex& c = mesh.vertices.at(mesh.indices[i + 2]);
        const auto n = glm::cross(b.position - a.position, c.position - a.position);
        require(glm::dot(n, a.normal) > 0 && glm::dot(n, b.normal) > 0 &&
                glm::dot(n, c.normal) > 0, "Inward or degenerate triangle");
    }
}

void checkLink(const MeshData& mesh, const Sphere& a, const Sphere& b, float radius) {
    glm::mat4 m(1);
    require(linkModel(a, b, radius, m) && glm::determinant(m) > 0, "Bad transform");
    const auto dir = glm::normalize(b.center - a.center);
    const auto normalMatrix = glm::transpose(glm::inverse(glm::mat3(m)));
    for (const auto& v : mesh.vertices) {
        const auto p = glm::vec3(m * glm::vec4(v.position, 1));
        const auto& s = v.position.z == 0 ? a : b;
        require(glm::distance(p, s.center) < s.radius, "Uncovered cylinder end");
        const float radialDistance = glm::length(glm::cross(p - a.center, dir));
        require(std::abs(radialDistance - radius) < 2e-5f, "Wrong radius");
        const auto n = glm::normalize(normalMatrix * v.normal);
        require(std::abs(glm::dot(dir, n)) < 1e-5f, "Normal not perpendicular to axis");
    }
}

void checkGraph(bool spatial) {
    const auto graph = makeGraph(spatial);
    const auto& layers = graph.layers;
    require(layers[0].size() == 2 && layers[1].size() == Network::H &&
            layers[2].size() == Network::H && layers[3].size() == 1, "Layer width");
    require(graph.nodeCount() == 2 * Network::H + 3, "Neuron count");
    std::size_t index = 0;
    for (std::size_t k = 0; k + 1 < layers.size(); ++k) {
        for (std::size_t j = 0; j < layers[k + 1].size(); ++j) {
            for (std::size_t i = 0; i < layers[k].size(); ++i) {
                const auto& edge = graph.links.at(index++);
                require(edge.layer == k && edge.from == i && edge.to == j, "Missing or duplicate link");
                const auto& a = layers[k][i];
                const auto& b = layers[k + 1][j];
                const glm::vec3 start(edge.model[3]);
                const glm::vec3 end(edge.model[3] + edge.model[2]);
                require(glm::distance(start, a.center) < a.radius &&
                        glm::distance(end, b.center) < b.radius, "Incorrect endpoints");
            }
        }
    }
    require(index == graph.links.size(), "Extra links");
    std::cout << (spatial ? "3D" : "Flat") << ": " << graph.nodeCount()
              << " neurons, " << index << " links OK\n";
}

void checkGraphChanges() {
    Training t;
    const auto initial = t.net;
    auto graph = makeGraph(true);
    int changeCount = 0;
    for (int epoch : {0, 100, 800}) {
        while (t.epoch < epoch) t.step();
        const auto state = t.net.forward(t.probe().x, t.probe().y);
        updateGraph(graph, t.net, t.probe(), state, &initial);
        changeCount = 0;
        int signFlips = 0;
        for (const auto& link : graph.links) {
            const double before = linkWeight(initial.weights(), link);
            const double now = linkWeight(t.net.weights(), link);
            require(link.weight == now && link.shown == now - before, "Incorrect weight difference");
            if (std::abs(link.shown) >= 0.5) ++changeCount;
            if (before * now < 0) ++signFlips;
            const double amount = std::abs(link.shown);
            const double r = 0.0045 + 0.038 * amount / (0.65 + amount);
            require(std::abs(glm::length(glm::vec3(link.model[0])) - r) < 1e-6, "Change radius");
            if (amount >= 0.5)
                require((link.color.g > link.color.r) == (link.shown > 0), "Change sign");
            const auto& a = graph.layers[link.layer][link.from];
            const auto& b = graph.layers[link.layer + 1][link.to];
            require(glm::distance(glm::vec3(link.model[3]), a.center) < a.radius &&
                    glm::distance(glm::vec3(link.model[3] + link.model[2]), b.center) < b.radius,
                    "Cylinder disconnected after sphere resizing");
        }
        require(changeCount == (epoch == 0 ? 0 : epoch == 100 ? 11 : 40), "XOR change filter");
        std::cout << "Epoch " << epoch << ": sign flips " << signFlips
                  << ", abs(dw) >= 0.5: " << changeCount << "\n";
    }

    const float large = graph.layers[3][0].radius;
    const auto saved = graph.links.back().shown;
    t.select(1);
    const auto state = t.net.forward(t.probe().x, t.probe().y);
    updateGraph(graph, t.net, t.probe(), state, &initial);
    require(large > 2 * graph.layers[3][0].radius && graph.links.back().shown == saved,
            "Probe changed link values or failed to resize output");
    updateGraph(graph, t.net, t.probe(), state, nullptr);
    require(graph.layers[3][0].radius == baseRadius(3), "Restore original node size");
    for (const auto& link : graph.links) require(link.shown == link.weight, "Restore weights");
}

void checkForwardPulse() {
    Training t;
    const auto initial = t.net;
    for (int i = 0; i < 100; ++i) t.step();
    auto graph = makeGraph(true);
    for (const auto& point : t.probes) {
        const auto state = t.net.forward(point.x, point.y);
        updateGraph(graph, t.net, point, state, &initial);
        const auto& params = t.net.weights();
        auto sum1 = params.b1;
        auto sum2 = params.b2;
        double sum3 = params.b3;
        for (const auto& link : graph.links) {
            const double value = contribution(link, point, state);
            if (link.layer == 0) sum1[link.to] += value;
            if (link.layer == 1) sum2[link.to] += value;
            if (link.layer == 2) sum3 += value;
            const auto& a = graph.layers[link.layer][link.from];
            const auto& b = graph.layers[link.layer + 1][link.to];
            require(glm::distance(signalPosition(link, 0), a.center) < a.radius &&
                    glm::distance(signalPosition(link, 1), b.center) < b.radius, "Pulse endpoints");
        }
        for (std::size_t j = 0; j < Network::H; ++j) {
            require(std::abs(std::tanh(sum1[j]) - state.h1[j]) < 1e-12, "Input contributions");
            require(std::abs(std::tanh(sum2[j]) - state.h2[j]) < 1e-12, "Hidden contributions");
        }
        require(std::abs(sum3 - state.logit) < 1e-12, "Output contributions");
    }

    ForwardPulse pulse;
    pulse.play(10, false);
    for (std::size_t k = 0; k < 3; ++k) {
        pulse.tick(10.0 + double(k));
        require(pulse.flash(k) == 1, "Layer highlight");
        pulse.tick(10.5 + double(k));
        int count = 0;
        for (const auto& link : graph.links) {
            const float u = pulse.progress(link);
            if (u >= 0 && u < 1) {
                require(link.layer == k, "Wrong pulse stage");
                ++count;
            }
        }
        require(count == (k == 0 ? 16 : k == 1 ? 64 : 8), "Pulse count");
    }
    pulse.tick(13.0);
    require(pulse.flash(3) == 1, "Output highlight");
    pulse.tick(13.61);
    require(!pulse.active && pulse.linkBrightness() == 1, "End playback");
    pulse.play(0, true);
    pulse.tick(2 * ForwardPulse::duration + 0.5);
    require(pulse.active && std::abs(pulse.time - 0.5f) < 1e-5f, "Pulse loop");
    pulse.stop();
    require(!pulse.active && !pulse.loop, "Stop playback");
    std::cout << "Four XOR probes, contributions, timing and pulse positions OK\n";
}

void checkSurface() {
    Surface surface;
    Training t;
    for (unsigned n : {25u, 50u, 100u}) {
        surface.resize(n);
        surface.update(t.net);
        const auto& v = surface.mesh.vertices;
        const auto& idx = surface.mesh.indices;
        require(v.size() == n * n && idx.size() == 6 * (n - 1) * (n - 1), "Grid size");
        for (unsigned i = 0; i < n * n; ++i) {
            const unsigned col = i % n, row = i / n;
            const double x = 2.0 * col / (n - 1) - 1, y = 2.0 * row / (n - 1) - 1;
            const auto& p = v[i].position;
            require(std::abs(x - p.x) < 1e-6 && std::abs(y - p.y) < 1e-6 &&
                    std::abs(p.z - t.net.forward(x, y).p) < 1e-6, "Grid coordinates or prediction");
            require(std::abs(surface.heightAt(p.x, p.y) - p.z) < 1e-5f, "Grid vertex height");
            const auto& normal = v[i].normal;
            const auto dx = v[col + 1 < n ? i + 1 : i].position - v[col ? i - 1 : i].position;
            const auto dy = v[row + 1 < n ? i + n : i].position - v[row ? i - n : i].position;
            require(normal.z > 0 && std::abs(glm::length(normal) - 1) < 1e-5f &&
                    std::abs(glm::dot(normal, dx)) < 1e-6f &&
                    std::abs(glm::dot(normal, dy)) < 1e-6f, "Surface normal");
        }
        for (std::size_t i = 0; i < idx.size(); i += 3) {
            const auto a = v.at(idx[i]).position, b = v.at(idx[i + 1]).position;
            const auto c = v.at(idx[i + 2]).position;
            require(glm::cross(b - a, c - a).z > 0, "Surface winding");
            const auto center = (a + b + c) / 3.0f;
            require(std::abs(surface.heightAt(center.x, center.y) - center.z) < 1e-5f,
                    "Marker height inside triangle");
        }
        std::cout << n << "x" << n << ": " << idx.size() / 3 << " triangles OK\n";
    }
    const auto indices = surface.mesh.indices;
    const auto z = surface.heightAt(-0.6f, 0.6f);
    static std::vector<int> milestones;
    t.onProgress = [](int epoch, const Metrics&) { milestones.push_back(epoch); };
    t.speed = 80;
    t.toggle(0.0);
    for (int i = 1; i <= 100; ++i) t.tick(i * 0.125); // 8 эпох за один кадр
    require(!t.running && t.epoch == 800 && milestones == std::vector<int>({100, 200, 300, 400,
            500, 600, 700, 800}), "Missed progress callback");
    surface.update(t.net);
    require(indices == surface.mesh.indices && surface.heightAt(-0.6f, 0.6f) > z + 0.1f,
            "Dynamic surface update");
    std::cout << "Surface update and epoch logging OK\n";
}

void checkTrainingView() {
    Training training;
    const auto start = training.metrics;
    training.select(-1);
    require(training.probe().label == 0, "Previous probe");
    training.select(1);
    require(training.selected == 0, "Next probe");
    training.toggle(0.0);
    training.tick(0.1);
    require(training.epoch == 2, "Time step");
    training.toggle(0.1);
    training.tick(5.0);
    require(!training.running && training.epoch == 2, "Pause");
    training.step();
    require(training.epoch == 3 && training.metrics.loss < start.loss, "Single step");

    const auto& w = training.net.weights();
    for (bool spatial : {false, true}) {
        auto graph = makeGraph(spatial);
        updateWeights(graph, w);
        for (const auto& link : graph.links) {
            double expected = 0.0;
            switch (link.layer) {
                case 0: expected = w.w1.at(link.to).at(link.from); break;
                case 1: expected = w.w2.at(link.to).at(link.from); break;
                case 2: expected = w.w3.at(link.from); break;
            }
            require(link.weight == expected, "Wrong weight");
            require((expected > 0) == (link.color.b > link.color.r) &&
                    (expected < 0) == (link.color.b < link.color.r), "Weight color");
            const double r = 0.0045 + 0.024 * std::abs(expected) / (1.0 + std::abs(expected));
            require(std::abs(glm::length(glm::vec3(link.model[0])) - r) < 1e-6, "Weight radius");
        }
    }

    for (const auto& q : training.probes) {
        const auto state = training.net.forward(q.x, q.y);
        require(std::abs(neuronLevel(q, state, 0, 0) - (1 + q.x) / 2) < 1e-6, "X input");
        require(std::abs(neuronLevel(q, state, 0, 1) - (1 + q.y) / 2) < 1e-6, "Y input");
        for (std::size_t i = 0; i < Network::H; ++i) {
            require(std::abs(neuronLevel(q, state, 1, i) - (1 + state.h1[i]) / 2) < 1e-6, "H1");
            require(std::abs(neuronLevel(q, state, 2, i) - (1 + state.h2[i]) / 2) < 1e-6, "H2");
        }
        require(std::abs(neuronLevel(q, state, 3, 0) - state.p) < 1e-6, "Output");
    }
    training.reset();
    require(!training.running && training.epoch == 0 && training.metrics.loss == start.loss, "Reset");
    std::cout << "XOR training controls, weights and activations OK\n";
}
}

int main() {
    try {
        const auto mesh = makeCylinder();
        checkTriangles(mesh);
        checkGraph(false);
        checkGraph(true);
        checkTrainingView();
        checkGraphChanges();
        checkSurface();
        checkForwardPulse();
        const Sphere a{{1, 2, -3}, 0.5f, {}};
        int count = 0;
        for (int i = -3; i <= 3; ++i)
            for (int j = -3; j <= 3; ++j)
                for (int k = -3; k <= 3; ++k) {
                    if (i == 0 && j == 0 && k == 0) continue;
                    const Sphere b{a.center + 2.0f * glm::vec3(i, j, k), 0.75f, {}};
                    for (float r : {0.01f, 0.055f, 0.095f, 0.3f}) {
                        checkLink(mesh, a, b, r);
                        ++count;
                    }
                }
        glm::mat4 m(1);
        const Sphere other{{5, 6, 7}, 0.6f, {}};
        require(!linkModel(a, a, 0.04f, m), "Same center");
        require(!linkModel(a, {{1, 2, -2.5f}, 0.6f, {}}, 0.04f, m), "Overlap");
        require(!linkModel(a, other, 0.5f, m), "Oversized radius");
        require(!linkModel(a, other, 0, m), "Zero radius");
        std::cout << count << " transforms and 4 invalid inputs checked. Geometry OK\n";
    } catch (const std::exception& e) {
        std::cerr << "Geometry test failed: " << e.what() << '\n';
        return 1;
    }
}
