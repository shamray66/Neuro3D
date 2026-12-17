#include "Network.h"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
namespace {
const fs::path output = "results";
constexpr int epochs = 800;
constexpr double learningRate = 0.3;
constexpr std::size_t side = 100;

std::ofstream csv(const std::string& name) {
    std::ofstream file(output / name);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file << std::setprecision(17);
    return file;
}

void saveSurface(const Network& net, const std::string& name, int epoch) {
    const auto p = net.surface(side);
    auto file = csv(name + "_grid_" + std::to_string(epoch) + ".csv");
    for (std::size_t i = 0; i < p.size(); ++i)
        file << p[i] << ((i + 1) % side == 0 ? '\n' : ',');
    file.close();
}

void run(Task task, const std::string& name) {
    const auto train = makeDataset(task, 512, 2026);
    const auto test = makeDataset(task, 2048, 2027);
    Network net(42);
    auto samples = csv(name + "_train.csv");
    samples << "x,y,label\n";
    for (const Sample& s : train)
        samples << s.x << ',' << s.y << ',' << s.label << '\n';
    samples.close();

    auto log = csv(name + "_metrics.csv");
    log << "epoch,train_loss,train_accuracy,test_loss,test_accuracy\n";
    std::cout << "\n" << name << "   train=512  test=2048  seed=42  lr=" << learningRate
              << "\nEpoch    Train BCE    Train acc     Test BCE     Test acc\n";
    for (int epoch = 0; epoch <= epochs; ++epoch) {
        if (epoch > 0) net.trainEpoch(train, learningRate);
        if (epoch % 10 == 0) {
            const Metrics a = net.evaluate(train);
            const Metrics b = net.evaluate(test);
            log << epoch << ',' << a.loss << ',' << a.accuracy << ','
                << b.loss << ',' << b.accuracy << '\n';
            if (epoch == 0 || epoch == 10 || epoch == 50 || epoch % 200 == 0) {
                std::cout << std::setw(5) << epoch << std::fixed << std::setprecision(5)
                          << std::setw(13) << a.loss << std::setprecision(2)
                          << std::setw(12) << a.accuracy * 100 << '%'
                          << std::setprecision(5) << std::setw(13) << b.loss
                          << std::setprecision(2) << std::setw(12) << b.accuracy * 100 << "%\n";
            }
        }
        if (epoch == 0 || epoch == 50 || epoch == epochs) saveSurface(net, name, epoch);
    }
    log.close();
    auto predictions = csv(name + "_test.csv");
    predictions << "x,y,label,predicted_probability\n";
    for (const Sample& s : test)
        predictions << s.x << ',' << s.y << ',' << s.label << ','
                    << net.forward(s.x, s.y).p << '\n';
    predictions.close();
    if (task == Task::Xor) {
        std::cout << "\nXOR predictions (x, y) -> P(class 1)\n";
        for (double x : {-0.6, 0.6})
            for (double y : {-0.6, 0.6})
                std::cout << '(' << x << ", " << y << ") -> "
                          << std::setprecision(6) << net.forward(x, y).p
                          << std::setprecision(2) << '\n';
    }
}
}

int main() {
    try {
        fs::create_directories(output);
        run(Task::Linear, "linear");
        run(Task::Xor, "xor");
        std::cout << "\nCSV output: " << fs::absolute(output) << '\n';
    } catch (const std::exception& e) {
        std::cerr << "Run failed: " << e.what() << '\n';
        return 1;
    }
}
