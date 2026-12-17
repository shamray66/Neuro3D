#include "Network.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void checkGradient() {
    Network net(42);
    const auto data = makeDataset(Task::Xor, 17, 11);
    net.trainEpoch(data, 0.3); // Проверяем и ненулевые смещения.
    auto p = net.weights();
    const auto g = net.gradient(data);
    int count = 0;
    double maxError = 0;
    auto check = [&](double& value, double analytic) {
        const double old = value;
        const double h = 1e-5;
        value = old + h;
        const double plus = Network(p).evaluate(data).loss;
        value = old - h;
        const double minus = Network(p).evaluate(data).loss;
        value = old;
        const double numeric = (plus - minus) / (2 * h);
        const double error = std::abs(numeric - analytic);
        require(error < 1e-7, "Gradient mismatch");
        maxError = std::max(maxError, error);
        ++count;
    };
    for (std::size_t i = 0; i < Network::H; ++i) {
        for (std::size_t k = 0; k < 2; ++k) check(p.w1[i][k], g.w1[i][k]);
        check(p.b1[i], g.b1[i]);
        for (std::size_t k = 0; k < Network::H; ++k) check(p.w2[i][k], g.w2[i][k]);
        check(p.b2[i], g.b2[i]);
        check(p.w3[i], g.w3[i]);
    }
    check(p.b3, g.b3);
    std::cout << "Gradients: " << count << ", max abs error = " << maxError << '\n';
}

void checkSurface() {
    Network net(42);
    net.trainEpoch(makeDataset(Task::Linear, 64, 2026), 0.3);
    const auto before = net.forward(0.25, 0.4);
    for (std::size_t n : {25, 50, 100}) {
        const auto grid = net.surface(n);
        require(grid.size() == n * n, "Wrong grid size");
        for (std::size_t i = 0; i < grid.size(); ++i) {
            const double x = 2.0 * (i % n) / (n - 1) - 1;
            const double y = 2.0 * (i / n) / (n - 1) - 1;
            require(grid[i] >= 0 && grid[i] <= 1, "Invalid probability");
            require(std::abs(grid[i] - net.forward(x, y).p) < 1e-12, "Grid mismatch");
        }
        std::cout << "Grid " << n << "x" << n << " OK\n";
    }
    const auto after = net.forward(0.25, 0.4);
    require(before.h1 == after.h1 && before.h2 == after.h2 && before.p == after.p,
            "Surface changed model state");
    for (double z : {-1000.0, 1000.0}) {
        Network::Parameters p{};
        p.b3 = z;
        const auto m = Network(p).evaluate({{0, 0, 0}, {0, 0, 1}});
        require(m.loss == 500.0 && m.accuracy == 0.5, "Unstable BCE");
    }
}

void checkTraining() {
    for (auto task : {Task::Linear, Task::Xor}) {
        const auto train = makeDataset(task, 512, 2026);
        const auto test = makeDataset(task, 2048, 2027);
        std::cout << (task == Task::Linear ? "linear" : "xor") << "\n";
        for (unsigned seed = 42; seed <= 46; ++seed) {
            Network net(seed);
            const double start = net.evaluate(train).loss;
            for (int epoch = 0; epoch < 800; ++epoch) net.trainEpoch(train, 0.3);
            const auto m = net.evaluate(test);
            std::cout << "seed=" << seed << " test_bce=" << std::setprecision(9)
                      << m.loss << " test_acc=" << m.accuracy << '\n';
            require(net.evaluate(train).loss < start && std::isfinite(m.loss),
                    "Loss check failed");
            require(m.accuracy >= (task == Task::Linear ? 0.99 : 0.95),
                    "Accuracy too low");
        }
    }
}
}

int main() {
    try {
        checkGradient();
        checkSurface();
        checkTraining();
        std::cout << "All tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << '\n';
        return 1;
    }
}
