#pragma once

// Подключается только в Bench4, Bench6, Bench8. Работает с реальным циклом Graphics.cpp.
#include "App.h"
#include "Surface.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>
#include <omp.h>

namespace app {
class Benchmark {
public:
    using Clock = std::chrono::steady_clock;
private:
    struct Case { unsigned side; int interval; bool omp; };
    static constexpr int warmup = 12, frames = 120, repeats = 5;
    std::vector<Case> cases{{0,1,false}, {100,1,false}};
    std::size_t next = 0;
    int frame = 0, repeat = 1;
    Case current{};
    const std::string id = std::to_string(Network::H);
    std::ofstream raw, summary;
    std::vector<double> times, updates;
    Clock::time_point started;
    double updateMs = 0;

    static double ms(Clock::time_point t) {
        return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
    }

    static void file(std::ofstream& out, const std::string& path) {
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out.open(path);
        out << std::setprecision(12);
    }

    // Вне кадров измеряем пересчёт высот и нормалей, без передачи в OpenGL.
    void checkAndTimeCPU(GLFWwindow* window) {
        std::ofstream out;
        file(out, "cpu_" + id + ".csv");
        out << "hidden,grid,epoch,repeat,threads,iterations,mesh_ms\n";
        Training t;
        for (int epoch : {0, 100, 800}) {
            while (t.epoch < epoch) t.step();
            for (unsigned n : {25u, 50u, 100u}) {
                const auto a = t.net.surface(n, false), b = t.net.surface(n, true);
                if (a != b) throw std::runtime_error("Serial and optimized grids differ");
                for (std::size_t i = 0; i < a.size(); ++i)
                    if (!std::isfinite(a[i]) || a[i] < 0 || a[i] > 1)
                        throw std::runtime_error("Invalid grid probability");
            }
        }
        std::cout << "Exact agreement on all grids at epochs 0, 100, 800.\n";
        t.reset();
        for (int i = 0; i < 200; ++i) t.step();
        for (unsigned n : {25u, 50u, 100u}) {
            Surface mesh;
            mesh.resize(n);
            for (int r = 1; r <= 5; ++r) {
                for (int j = 0; j < (n == 25 ? 1 : 2); ++j) {
                    const bool opt = n >= 50 && (j + r) % 2 == 0;
                    for (int k = 0; k < 3; ++k) mesh.update(t.net, opt);
                    const int count = 24;
                    const auto start = Clock::now();
                    for (int k = 0; k < count; ++k) mesh.update(t.net, opt);
                    const double elapsed = ms(start);
                    out << id << ',' << n << ",200," << r << ',' << (opt ? 4 : 1)
                        << ',' << count << ',' << elapsed / count << '\n';
                    glfwPollEvents();
                    if (glfwWindowShouldClose(window)) throw std::runtime_error("Cancelled");
                }
            }
        }
        out.close();
    }

    void writeRun() {
        const double total = std::accumulate(times.begin(), times.end(), 0.0);
        const double updateTotal = std::accumulate(updates.begin(), updates.end(), 0.0);
        std::sort(times.begin(), times.end());
        const auto p95 = times[std::size_t(std::ceil(0.95 * frames)) - 1];
        summary << id << ',' << (current.side ? "surface" : "graph") << ',' << current.side
                << ',' << current.interval << ',' << (current.omp ? 4 : 1) << ',' << repeat
                << ',' << frames << ',' << updates.size() << ',' << total / frames
                << ',' << p95 << ',' << 1000.0 * frames / total << ',';
        if (!updates.empty()) summary << updateTotal / updates.size();
        summary << '\n';
        summary.flush();
        raw.flush();
        std::cout << "H=" << id << "  N=" << current.side << "  step=" << current.interval
                  << "  threads=" << (current.omp ? 4 : 1) << "  run=" << repeat
                  << "  ms=" << total / frames << "  fps=" << 1000.0 * frames / total << std::endl;
    }

public:
    explicit Benchmark(GLFWwindow* window) {
        int team = 0;
        omp_set_dynamic(0);
        #pragma omp parallel num_threads(4)
        {
            #pragma omp single
            team = omp_get_num_threads();
        }
        if (team != 4) throw std::runtime_error("OpenMP team must have four threads");
        int w, h, samples;
        glfwGetFramebufferSize(window, &w, &h);
        glGetIntegerv(GL_SAMPLES, &samples);
        std::ofstream env;
        file(env, "environment_" + id + ".txt");
        env << "Renderer: " << glGetString(GL_RENDERER) << "\nVendor: " << glGetString(GL_VENDOR)
            << "\nOpenGL: " << glGetString(GL_VERSION) << "\nGLFW: " << glfwGetVersionString()
            << "\nFramebuffer: " << w << "x" << h << "\nSamples: " << samples
            << "\nRequested swap interval: 0\nThreads: " << team << "\nOpenMP: " << _OPENMP;
#ifdef _MSC_VER
        env << "\nMSVC: " << _MSC_VER;
#else
        env << "\nCompiler: " << __VERSION__;
#endif
#ifdef NDEBUG
        env << "\nNDEBUG: yes\n";
#else
        throw std::runtime_error("Choose Release");
#endif
        env.close();
        if (w != 1120 || h != 660) throw std::runtime_error("Unexpected framebuffer size");
        if (Network::H == 8) cases.insert(cases.end(), {
            {100,1,true}, {25,1,false}, {50,1,false}, {50,1,true}, {100,2,false}, {100,4,false}});
        file(summary, "summary_" + id + ".csv");
        file(raw, "frames_" + id + ".csv");
        summary << "hidden,scene,grid,interval,threads,repeat,frames,updates,mean_ms,p95_ms,fps,refresh_ms\n";
        raw << "hidden,scene,grid,interval,threads,repeat,epoch,frame_ms,refresh_ms\n";
        times.reserve(frames);
        updates.reserve(frames);
        checkAndTimeCPU(window);
    }

    bool begin(GLFWwindow* window) {
        if (next == cases.size()) {
            if (++repeat > repeats) {
                raw.close();
                summary.close();
                std::cout << "COMPLETE H=" << id << std::endl;
                return false;
            }
            next = 0;
            std::reverse(cases.begin(), cases.end());
        }
        if (frame == 0) {
            current = cases[next];
            times.clear();
            updates.clear();
            surfaceView = current.side != 0;
            gridSide = current.side;
            showPoints = surfaceView;
            training.reset();
            for (int i = 0; i < 60; ++i) training.step();
            glFinish();
        }
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        if (w != 1120 || h != 660 || glfwGetWindowAttrib(window, GLFW_ICONIFIED))
            throw std::runtime_error("Keep the benchmark window open and visible");
        updateMs = 0;
        started = Clock::now();
        training.step(); // Одинаковая последовательность весов во всех повторах.
        return true;
    }

    bool needRefresh() const { return frame % current.interval == 0; }
    bool parallel() const { return current.omp; }
    void updated(Clock::time_point start) { updateMs = ms(start); }

    void end(GLFWwindow* window) {
        glFinish();
        const double elapsed = ms(started);
        if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL error");
        if (frame >= warmup) {
            times.push_back(elapsed);
            raw << id << ',' << (current.side ? "surface" : "graph") << ',' << current.side
                << ',' << current.interval << ',' << (current.omp ? 4 : 1) << ',' << repeat
                << ',' << training.epoch << ',' << elapsed << ',';
            if (current.side && needRefresh()) {
                updates.push_back(updateMs);
                raw << updateMs;
            }
            raw << '\n';
        }
        if (++frame == warmup + frames) {
            writeRun();
            frame = 0;
            ++next;
        }
        glfwPollEvents();
        if (glfwWindowShouldClose(window)) throw std::runtime_error("Cancelled");
    }
};
}
