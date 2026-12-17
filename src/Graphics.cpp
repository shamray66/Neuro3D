#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "OrbitCamera.h"
#include "NetworkGraph.h"
#include "Training.h"
#include "Surface.h"
#include "App.h"
#include <imgui.h>
#include <memory>
#include <iomanip>
#include <sstream>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <string>

#ifdef NEURO_BENCH
#include "Benchmark.h"
#endif

namespace app {
OrbitCamera initialSurfaceCamera() {
    OrbitCamera c;
    c.distance = 6.9f;
    c.target.y = -0.28f;
    c.pitch = 32.0f;
    c.yaw = -28.0f;
    return c;
}

OrbitCamera graphCamera;
OrbitCamera surfaceCamera = initialSurfaceCamera();
OrbitCamera& activeCamera() { return surfaceView ? surfaceCamera : graphCamera; }

int dragButton = -1;
double lastX = 0.0, lastY = 0.0;

void selectProbe(int index) {
    training.select(index - training.selected);
    if (surfaceView) showProbe = true;
    else if (!training.running && !previewInitial) pulse.play(glfwGetTime(), pulse.loop);
}

// И кнопки панели, и клавиатура вызывают одни и те же команды.
void command(int key, int action) {
    if (key == GLFW_KEY_C) {
        previewInitial = !surfaceView && action != GLFW_RELEASE;
        if (previewInitial) pulse.stop();
        return;
    }
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_SPACE || key == GLFW_KEY_N || key == GLFW_KEY_T || key == GLFW_KEY_TAB)
        pulse.stop();
    if (key == GLFW_KEY_SPACE) training.toggle(glfwGetTime());
    if (key == GLFW_KEY_N) training.step();
    if (key == GLFW_KEY_T) training.reset();
    if (key == GLFW_KEY_LEFT || key == GLFW_KEY_RIGHT) {
        selectProbe(training.selected + (key == GLFW_KEY_LEFT ? -1 : 1));
    }
    if (key == GLFW_KEY_UP) training.speed = std::min(80, training.speed * 2);
    if (key == GLFW_KEY_DOWN) training.speed = std::max(5, training.speed / 2);
    if (key == GLFW_KEY_F1) {
        panelVisible = !panelVisible;
        dragButton = -1;
    }
    if (key == GLFW_KEY_TAB) {
        previewInitial = false;
        surfaceView = !surfaceView;
        dragButton = -1;
        return;
    }
    if (surfaceView) {
        if (key == GLFW_KEY_Q) showProbe = !showProbe;
        if (key == GLFW_KEY_P) showPoints = !showPoints;
        if (key == GLFW_KEY_G) gridSide = gridSide == 50 ? 100 : gridSide == 100 ? 25 : 50;
        if (key == GLFW_KEY_W) surfaceWire = !surfaceWire;
        if (key == GLFW_KEY_R || key == GLFW_KEY_1 || key == GLFW_KEY_2 || key == GLFW_KEY_3) {
            surfaceCamera = initialSurfaceCamera();
            topView = key == GLFW_KEY_3;
            dragButton = -1;
            if (key == GLFW_KEY_R) surfaceWire = false;
            if (key == GLFW_KEY_2) {
                surfaceCamera.yaw = 24.0f;
                surfaceCamera.pitch = 12.0f;
            }
            if (topView) {
                surfaceCamera.target = glm::vec3(0.0f);
                surfaceCamera.pitch = 89.0f;
                surfaceCamera.yaw = 0;
                surfaceCamera.distance = 5.3f;
            }
        }
        return;
    }
    if ((key == GLFW_KEY_F || key == GLFW_KEY_A) && !previewInitial) {
        if (training.running) training.toggle(glfwGetTime());
        if (key == GLFW_KEY_A && pulse.loop) pulse.stop();
        else pulse.play(glfwGetTime(), key == GLFW_KEY_A);
    }
    if (key == GLFW_KEY_D) changes = !changes;
    if (key == GLFW_KEY_H) strongOnly = !strongOnly;
    auto& camera = graphCamera;
    if (key == GLFW_KEY_L) showLinks = !showLinks;
    if (key == GLFW_KEY_V) spatial = !spatial;
    if (key == GLFW_KEY_B) {
        linkGroup = (linkGroup + 1) % 4;
        showLinks = true;
    }
    if (key == GLFW_KEY_W) wireframe = !wireframe;
    if (key == GLFW_KEY_R || key == GLFW_KEY_1 || key == GLFW_KEY_2 || key == GLFW_KEY_3) {
        camera = OrbitCamera{};
        dragButton = -1;
        if (key == GLFW_KEY_R) {
            wireframe = false;
            showLinks = true;
            spatial = true;
            linkGroup = 0;
            strongOnly = false;
        }
        if (key == GLFW_KEY_2) {
            camera.yaw = -24.0f;
            camera.distance = 6.1f;
            camera.pitch = 14.0f;
        }
        if (key == GLFW_KEY_3) {
            camera.pitch = 54.0f;
            camera.distance = 6.2f;
        }
    }
}

void onKey(GLFWwindow* window, int key, int, int action, int) {
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) glfwSetWindowShouldClose(window, GLFW_TRUE);
    if (panelVisible && ImGui::GetIO().WantTextInput && key != GLFW_KEY_F1 &&
        key != GLFW_KEY_ESCAPE && action != GLFW_RELEASE) return;
    command(key, action);
}

bool overPanel(GLFWwindow* window) {
    if (!panelVisible) return false;
    int w, h;
    double x, y;
    glfwGetWindowSize(window, &w, &h);
    glfwGetCursorPos(window, &x, &y);
    // При быстром переходе с панели на сцену проверяем координаты текущего события.
    return x >= w - sidebar || y < header || y >= h - footer;
}

void onScroll(GLFWwindow* window, double, double delta) {
    if (overPanel(window)) return;
    activeCamera().zoom(static_cast<float>(delta));
}

void onButton(GLFWwindow* window, int button, int action, int) {
    if (button != GLFW_MOUSE_BUTTON_LEFT && button != GLFW_MOUSE_BUTTON_RIGHT) return;
    if (action == GLFW_PRESS) {
        if (overPanel(window)) return;
        dragButton = button;
        glfwGetCursorPos(window, &lastX, &lastY);
    } else if (button == dragButton) {
        dragButton = -1;
    }
}

void onCursor(GLFWwindow* window, double x, double y) {
    if (dragButton == -1) return;
    if (panelVisible && overPanel(window)) { dragButton = -1; return; }
    const float dx = static_cast<float>(x - lastX);
    const float dy = static_cast<float>(y - lastY);
    lastX = x;
    lastY = y;
    if (dragButton == GLFW_MOUSE_BUTTON_LEFT) {
        if (surfaceView) topView = false;
        activeCamera().orbit(dx, dy);
    } else {
        // Координаты мыши измеряются в единицах окна, а проекция зависит от буфера кадра.
        int w, h, fw, fh;
        glfwGetWindowSize(window, &w, &h);
        glfwGetFramebufferSize(window, &fw, &fh);
        if (panelVisible && w > 0 && h > 0) {
            fw -= int(std::lround(double(fw) * sidebar / w));
            fh -= int(std::lround(double(fh) * (header + footer) / h));
            w -= sidebar;
            h -= header + footer;
        }
        if (w > 0 && h > 0 && fw > 0 && fh > 0) {
            const float aspect = float(fw) / float(fh);
            if (surfaceView && topView) {
                const float scale = 2.0f * surfaceCamera.distance * std::tan(glm::radians(22.5f)) / float(std::min(w, h));
                surfaceCamera.target += glm::vec3(-dx, 0, -dy) * scale;
            } else {
                activeCamera().pan(dx * aspect * float(h) / float(w), dy, aspect, float(h));
            }
        }
    }
}

const char* vertexSource = R"(#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 vertexNormal;
uniform mat4 model, view, projection;
out vec3 localPos;
out vec3 worldPos;
out vec3 normal;
void main() {
    vec4 world = model * vec4(position, 1.0);
    localPos = position;
    worldPos = world.xyz;
    normal = transpose(inverse(mat3(model))) * vertexNormal;
    gl_Position = projection * view * world;
})";

const char* fragmentSource = R"(#version 330 core
in vec3 localPos;
in vec3 worldPos;
in vec3 normal;
uniform vec3 eye, baseColor;
uniform bool isLink;
uniform float level, flash;
uniform vec2 travel;
out vec4 color;
void main() {
    vec3 n = normalize(normal);
    vec3 l = normalize(vec3(-0.65, 0.85, 0.55));
    vec3 v = normalize(eye - worldPos);
    float diffuse = max(dot(n, l), 0.0);
    float specular = pow(max(dot(n, normalize(l + v)), 0.0), 52.0);
    float rim = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 3.0);
    vec3 lit = baseColor * (0.18 + 0.82 * diffuse)
             + vec3(0.8, 0.95, 1.0) * specular
             + (vec3(0.14) + 0.69 * baseColor) * rim;
    // Узкий яркий блик на тонкой связи при движении камеры мерцает.
    if (isLink) {
        lit = baseColor * (0.65 + 0.35 * diffuse);
        if (travel.x >= 0.0 && travel.x < 1.0) {
            float behind = travel.x - localPos.z;
            float tail = exp(-12.0 * abs(behind)) * step(0.0, behind);
            lit += vec3(0.4, 0.82, 1.0) * tail * travel.y;
        }
    }
    // Подсветка зависит от активации. При нуле контуры сферы остаются видимыми.
    else {
        lit = lit * (0.44 + 0.56 * level) + baseColor * (0.24 * level * level);
        lit += (0.5 + 0.5 * level) * flash * (0.32 + 0.53 * diffuse + 0.45 * rim)
             * (baseColor + vec3(0.36));
    }
    color = vec4(lit, 1.0);
})";

// Цвет и контур задаются вероятностью, интерполированной внутри треугольника.
const char* surfaceFragment = R"(#version 330 core
in vec3 localPos;
uniform bool topMap;
in vec3 normal;
out vec4 color;
void main() {
    float p = clamp(localPos.z, 0.0, 1.0);
    vec3 blue = vec3(0.10, 0.50, 0.94);
    vec3 neutral = vec3(0.96, 0.94, 0.83);
    vec3 orange = vec3(1.0, 0.42, 0.14);
    vec3 base = p < 0.5 ? mix(blue, neutral, 2.0 * p)
                        : mix(neutral, orange, 2.0 * p - 1.0);
    vec3 n = normalize(normal);
    if (!gl_FrontFacing) n = -n;
    float light = max(dot(n, normalize(vec3(-0.45, 0.88, 0.32))), 0.0);
    vec3 lit = topMap ? base : base * (0.54 + 0.52 * light);

    // Тонкая координатная сетка через 0,2 единицы помогает различить изгибы.
    vec2 uv = localPos.xy * 5.0;
    vec2 dist = abs(fract(uv + 0.5) - 0.5) / max(fwidth(uv), vec2(0.00001));
    float grid = 1.0 - smoothstep(0.0, 0.98, min(dist.x, dist.y));
    lit *= 1.0 - 0.24 * grid;
    float width = max(fwidth(p), 0.000001);
    float line = 1.0 - smoothstep(0.65, 1.6, abs(p - 0.5) / width);
    color = vec4(mix(lit, vec3(0.025, 0.055, 0.11), line), 1.0);
})";

// Вершина маркера хранит (x, y, высота сетки, истинный класс).
const char* markerVertex = R"(#version 330 core
layout(location = 0) in vec4 sampleData;
uniform mat4 mvp;
out float label;
void main() {
    gl_Position = mvp * vec4(sampleData.xyz, 1.0);
    label = sampleData.w;
})";

const char* markerFragment = R"(#version 330 core
in float label;
out vec4 color;
void main() {
    float r = length(gl_PointCoord - 0.5);
    if (r > 0.5) discard;
    if (label > 1.5) {
        if (r > 0.12 && r < 0.30) discard;
        color = vec4(r < 0.075 || (r > 0.35 && r < 0.445)
                     ? vec3(1.0, 0.94, 0.22) : vec3(0.02, 0.035, 0.08), 1.0);
        return;
    }
    vec3 fill = label > 0.5 ? vec3(0.91, 0.20, 0.035) : vec3(0.015, 0.16, 0.52);
    color = vec4(mix(fill, vec3(1.0), smoothstep(0.30, 0.40, r)), 1.0);
})";

// Мягкая светящаяся точка с белым центром. Масштаб зависит от перспективы.
const char* glowVertex = R"(#version 330 core
layout(location = 0) in vec4 particle;
uniform mat4 mvp;
uniform float height;
out float energy;
void main() {
    gl_Position = mvp * vec4(particle.xyz, 1.0);
    energy = particle.w;
    float size = (0.13 + 0.26 * energy) * height / max(gl_Position.w, 0.1);
    gl_PointSize = clamp(size, 6.0, 90.0);
})";

const char* glowFragment = R"(#version 330 core
in float energy;
out vec4 color;
void main() {
    vec2 d = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(d, d);
    float core = 1.0 - smoothstep(0.012, 0.085, r2);
    float halo = max(0.0, exp(-5.0 * r2) - 0.007);
    vec3 light = vec3(1.0) * core + vec3(0.18, 0.63, 1.0) * halo;
    color = vec4(light * (0.35 + energy), 1.0);
})";

GLuint compileShader(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048]{};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        glDeleteShader(shader);
        throw std::runtime_error(log);
    }
    return shader;
}

GLuint makeProgram(const char* fragmentText, const char* vertexText = vertexSource) {
    const GLuint program = glCreateProgram();
    const auto vertex = compileShader(GL_VERTEX_SHADER, vertexText);
    const auto fragment = compileShader(GL_FRAGMENT_SHADER, fragmentText);
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048]{};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        glDeleteProgram(program);
        throw std::runtime_error(log);
    }
    return program;
}

// По одному комплекту буферов на каждую форму, независимо от количества объектов.
struct Mesh {
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei count = 0;

    explicit Mesh(const MeshData& data, GLenum usage = GL_STATIC_DRAW) {
        count = static_cast<GLsizei>(data.indices.size());
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, data.vertices.size() * sizeof(Vertex),
                     data.vertices.data(), usage);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                              reinterpret_cast<const void*>(offsetof(Vertex, normal)));
        glGenBuffers(1, &ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, data.indices.size() * sizeof(unsigned),
                     data.indices.data(), GL_STATIC_DRAW);
        glBindVertexArray(0);
    }

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    ~Mesh() {
        glDeleteBuffers(1, &ebo);
        glDeleteBuffers(1, &vbo);
        glDeleteVertexArrays(1, &vao);
    }
};

// Для выборки и импульсов нужен один и тот же формат из четырёх чисел.
struct PointBuffer {
    GLuint vao = 0, vbo = 0;
    explicit PointBuffer(std::size_t count) {
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, count * sizeof(glm::vec4), nullptr, GL_DYNAMIC_DRAW);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), nullptr);
        glEnableVertexAttribArray(0);
        glBindVertexArray(0);
    }

    PointBuffer(const PointBuffer&) = delete;
    PointBuffer& operator=(const PointBuffer&) = delete;
    ~PointBuffer() {
        glDeleteBuffers(1, &vbo);
        glDeleteVertexArrays(1, &vao);
    }
    void upload(const std::vector<glm::vec4>& points) const {
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, points.size() * sizeof(glm::vec4), points.data());
    }
};

// Все импульсы текущего перехода рисуются одним вызовом.
struct Glow {
    const GLuint program = makeProgram(glowFragment, glowVertex);
    const GLint uMvp = glGetUniformLocation(program, "mvp");
    const GLint uHeight = glGetUniformLocation(program, "height");
    PointBuffer buffer;
    std::vector<glm::vec4> particles;

    explicit Glow(std::size_t count) : buffer(count) { particles.reserve(count); }
    ~Glow() { glDeleteProgram(program); }

    void add(const NetworkGraph::Link& link, float t, float energy, const glm::vec3& eye) {
        const auto center = signalPosition(link, t);
        // Переносим точку с оси на ближнюю поверхность цилиндра для теста глубины.
        const float radius = glm::length(glm::vec3(link.model[0]));
        const auto towardEye = eye - center;
        const float distance = glm::length(towardEye);
        if (distance <= radius) return;
        const glm::vec3 direction = towardEye / distance;
        const auto axis = glm::normalize(glm::vec3(link.model[2]));
        const float sine = glm::length(glm::cross(axis, direction));
        const float offset = (radius + 0.002f) / std::max(sine, 0.30f);
        particles.emplace_back(center + direction * offset, energy);
    }

    void draw(const glm::mat4& mvp, int height) {
        if (particles.empty()) return;
        buffer.upload(particles);
        glUseProgram(program);
        glUniformMatrix4fv(uMvp, 1, GL_FALSE, glm::value_ptr(mvp));
        glUniform1f(uHeight, float(height));
        glBindVertexArray(buffer.vao);
        glEnable(GL_PROGRAM_POINT_SIZE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(particles.size()));
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_PROGRAM_POINT_SIZE);
        particles.clear();
    }
};

struct SampleMarkers {
    const GLuint program = makeProgram(markerFragment, markerVertex);
    const GLint uMvp = glGetUniformLocation(program, "mvp");
    PointBuffer buffer;
    std::vector<glm::vec4> points;

    explicit SampleMarkers(std::size_t count) : buffer(count), points(count) {}
    ~SampleMarkers() { glDeleteProgram(program); }

    void update(const Surface& surface, const Dataset& data) {
        if (data.size() != points.size()) throw std::logic_error("Sample count changed");
        for (std::size_t i = 0; i < data.size(); ++i) {
            const float x = float(data[i].x), y = float(data[i].y);
            points[i] = {x, y, surface.heightAt(x, y) + 0.025f, float(data[i].label)};
        }
        buffer.upload(points);
    }

    void draw(const glm::mat4& mvp, int height, const Surface& surface, const Sample& probe) const {
        glUseProgram(program);
        glUniformMatrix4fv(uMvp, 1, GL_FALSE, glm::value_ptr(mvp));
        glBindVertexArray(buffer.vao);
        const float size = std::clamp(float(height) / 85.0f, 5.0f, 12.0f);
        if (showPoints) {
            glPointSize(size);
            glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(points.size()));
        }
        if (showProbe) {
            // Отдельная метка с кодом 2. Обучающая выборка остаётся неизменной.
            const float x = float(probe.x), y = float(probe.y);
            glDisableVertexAttribArray(0);
            glVertexAttrib4f(0, x, y, surface.heightAt(x, y) + 0.035f, 2.0f);
            glPointSize(4.0f * size);
            glDrawArrays(GL_POINTS, 0, 1);
            glEnableVertexAttribArray(0);
        }
    }
};

// Индексы и объём памяти меняются только при смене детализации.
struct SurfaceView {
    Surface surface;
    SampleMarkers markers{training.data.size()};
    std::unique_ptr<Mesh> gpu;
    int lastEpoch = -1;
    const GLuint program = makeProgram(surfaceFragment);
    const GLint uModel = glGetUniformLocation(program, "model");
    const GLint uView = glGetUniformLocation(program, "view");
    const GLint uProjection = glGetUniformLocation(program, "projection");

    const GLint uTopMap = glGetUniformLocation(program, "topMap");

    ~SurfaceView() { glDeleteProgram(program); }

    void refresh(const Training& state, unsigned n, bool parallel = true) {
        if (surface.side == n && lastEpoch == state.epoch) return;
        if (surface.side != n) {
            surface.resize(n);
            surface.update(state.net, parallel);
            gpu = std::make_unique<Mesh>(surface.mesh, GL_DYNAMIC_DRAW);
        } else {
            surface.update(state.net, parallel);
            const auto& vertices = surface.mesh.vertices;
            glBindBuffer(GL_ARRAY_BUFFER, gpu->vbo);
            glBufferSubData(GL_ARRAY_BUFFER, 0, vertices.size() * sizeof(Vertex), vertices.data());
        }
        markers.update(surface, state.data);
        lastEpoch = state.epoch;
    }

    void draw(const glm::mat4& view, const glm::mat4& projection, int height) const {
        glUseProgram(program);
        glUniform1i(uTopMap, topView);
        const auto model = Surface::model();
        glUniformMatrix4fv(uModel, 1, GL_FALSE, glm::value_ptr(model));
        glUniformMatrix4fv(uView, 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(uProjection, 1, GL_FALSE, glm::value_ptr(projection));
        glDisable(GL_CULL_FACE); // Поверхность открыта, её можно осмотреть снизу.
        glPolygonMode(GL_FRONT_AND_BACK, surfaceWire ? GL_LINE : GL_FILL);
        glBindVertexArray(gpu->vao);
        glDrawElements(GL_TRIANGLES, gpu->count, GL_UNSIGNED_INT, nullptr);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glEnable(GL_CULL_FACE);
        if (showPoints || showProbe) {
            // На карте склоны не должны обрезать края круглых маркеров.
            if (topView) glDisable(GL_DEPTH_TEST);
            markers.draw(projection * view * model, height, surface, training.probe());
            if (topView) glEnable(GL_DEPTH_TEST);
        }
    }
};

void runScene(GLFWwindow* window) {
    const GLuint program = makeProgram(fragmentSource);
    SurfaceView landscape;
    const auto sphereData = makeSphere();
    const auto cylinderData = makeCylinder();
    const Mesh sphereMesh(sphereData);
    const Mesh cylinderMesh(cylinderData);

    auto flatGraph = makeGraph(false);
    auto spatialGraph = makeGraph(true);
    Glow glow(spatialGraph.links.size());
    int displayedEpoch = -1, displayedProbe = -1;
    std::size_t changedLinks = 0;
    bool displayedChanges = false, displayedSpatial = false;
    const char* groupNames[] = {"All", "Input - H1", "H1 - H2", "H2 - Output"};
    std::string lastTitle;
    std::cout << "Layers: 2 -> " << Network::H << " -> " << Network::H << " -> 1\n"
              << "Neurons: " << flatGraph.nodeCount() << " | Links: " << flatGraph.links.size() << '\n';
    std::cout << "Sphere: " << sphereData.vertices.size() << " vertices, "
              << sphereMesh.count / 3 << " triangles per sphere\n"
              << "Cylinder: " << cylinderData.vertices.size() << " vertices, "
              << cylinderMesh.count / 3 << " triangles per link\n"
              << "F1: show/hide control panel | Click the small XOR map to select a probe\n"
              << "Tab: network / surface | G: grid size | P: samples | 3: top view (surface)\n"
              << "XOR | Space: run/pause | N: step | T: reset training | Up/Down: speed\n"
              << "F: play forward pass | A: loop on/off | Both pause training | Q: probe on surface\n"
              << "Arrows: select (x,y) | Target: true class | Pred: p >= 0.5 | p: probability of 1\n"
              << "D: changes / weights | Hold C: preview epoch 0 | Left/Right: input\n"
              << "Changes: mint = increase, amber = decrease since epoch 0 | H: abs(change) >= 0.5\n"
              << "Weights: cyan = positive, coral = negative | H: abs(weight) >= 0.5\n"
              << "LMB: orbit | RMB: pan | Scroll: zoom\n"
              << "1/2/3: views | V: layout | L: links | B: group | W: wireframe | R: reset view | Esc: exit\n";

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glClearColor(0.035f, 0.06f, 0.11f, 1.0f);
    glUseProgram(program);
    const GLint uView = glGetUniformLocation(program, "view");
    const GLint uProjection = glGetUniformLocation(program, "projection");
    const GLint uEye = glGetUniformLocation(program, "eye");
    const GLint uModel = glGetUniformLocation(program, "model");
    const GLint uColor = glGetUniformLocation(program, "baseColor");
    const GLint uLevel = glGetUniformLocation(program, "level");
    const GLint uFlash = glGetUniformLocation(program, "flash");
    const GLint uTravel = glGetUniformLocation(program, "travel");
    const GLint uIsLink = glGetUniformLocation(program, "isLink");

    auto draw = [&](const Mesh& mesh, const glm::mat4& model, glm::vec3 color) {
        glUniformMatrix4fv(uModel, 1, GL_FALSE, glm::value_ptr(model));
        glUniform3fv(uColor, 1, glm::value_ptr(color));
        glBindVertexArray(mesh.vao);
        glDrawElements(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, nullptr);
    };

    training.onProgress = [](int epoch, const Metrics& metrics) {
        std::cout << "Epoch " << epoch << " | train BCE " << metrics.loss
                  << " | train accuracy " << 100.0 * metrics.accuracy << "%\n";
    };
    training.onProgress(training.epoch, training.metrics);

#ifdef NEURO_BENCH
    Benchmark bench(window);
    training.onProgress = nullptr;
#endif
    while (!glfwWindowShouldClose(window)) {
#ifdef NEURO_BENCH
        if (!bench.begin(window)) break;
#endif
        const double now = glfwGetTime();
        training.tick(now);
        pulse.tick(now);
        beginPanel();
        // C временно меняет только источник данных для отрисовки.
        const auto& net = previewInitial ? initial : training.net;
        const int epoch = previewInitial ? 0 : training.epoch;
        const auto& metrics = previewInitial ? initialMetrics : training.metrics;
        int width, height, bottom = 0;
        glfwGetFramebufferSize(window, &width, &height);
        // glViewport задаётся в пикселях буфера. Окно и буфер могут иметь разный масштаб.
        int w, h;
        glfwGetWindowSize(window, &w, &h);
        if (panelVisible && w > 0 && h > 0) {
            bottom = int(std::lround(double(height) * footer / h));
            width -= int(std::lround(double(width) * sidebar / w));
            height -= int(std::lround(double(height) * (header + footer) / h));
        }
        int drawnLinks = 0;
        if (width > 0 && height > 0) {
            const float aspect = float(width) / float(height);
            const auto& camera = activeCamera();
            const auto eye = camera.eye();
            auto view = camera.view();
            auto projection = camera.projection(aspect);
            if (surfaceView && topView) {
                // Строго сверху, без перспективного искажения координат x и y.
                view = glm::lookAt(camera.target + glm::vec3(0, 6, 0), camera.target, glm::vec3(0, 0, -1));
                const float halfY = camera.distance * std::tan(glm::radians(22.5f)) / std::min(aspect, 1.0f);
                const float halfX = halfY * aspect;
                projection = glm::ortho(-halfX, halfX, -halfY, halfY, 0.1f, 100.0f);
            }
            glViewport(0, bottom, width, height);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            const Sample& point = training.probe();
            const auto state = net.forward(point.x, point.y);
            if (surfaceView) {
#ifdef NEURO_BENCH
                if (bench.needRefresh()) {
                    auto start = Benchmark::Clock::now();
                    landscape.refresh(training, gridSide, bench.parallel());
                    bench.updated(start);
                }
#else
                landscape.refresh(training, gridSide);
#endif
                landscape.draw(view, projection, height);
            } else {
                glUseProgram(program);
                glUniform3fv(uEye, 1, glm::value_ptr(eye));
                glUniformMatrix4fv(uView, 1, GL_FALSE, glm::value_ptr(view));
                glUniformMatrix4fv(uProjection, 1, GL_FALSE, glm::value_ptr(projection));
                glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
                auto& graph = spatial ? spatialGraph : flatGraph;
                if (displayedEpoch != epoch || displayedProbe != training.selected ||
                    displayedChanges != changes || displayedSpatial != spatial) {
                    updateGraph(graph, net, point, state, changes ? &initial : nullptr);
                    changedLinks = 0;
                    for (const auto& link : graph.links)
                        if (std::abs(link.shown) >= 0.5) ++changedLinks;
                    displayedEpoch = epoch;
                    displayedProbe = training.selected;
                    displayedChanges = changes;
                    displayedSpatial = spatial;
                }
                if (showLinks) {
                    glUniform1i(uIsLink, 1);
                    const float brightness = pulse.linkBrightness();
                    for (const auto& link : graph.links) {
                        if (linkGroup != 0 && link.layer + 1 != std::size_t(linkGroup)) continue;
                        if (strongOnly && std::abs(link.shown) < 0.5) continue;
                        const float t = pulse.progress(link);
                        float energy = 0;
                        if (t >= 0 && t < 1) {
                            const float magnitude = float(std::abs(contribution(link, point, state)));
                            energy = magnitude / (0.28f + magnitude);
                            if (energy > 0) glow.add(link, t, energy, eye);
                        }
                        glUniform2f(uTravel, t, energy);
                        draw(cylinderMesh, link.model, link.color * brightness);
                        ++drawnLinks;
                    }
                }
                glUniform1i(uIsLink, 0);
                for (std::size_t k = 0; k < graph.layers.size(); ++k) {
                    glUniform1f(uFlash, pulse.flash(k));
                    const auto& layer = graph.layers[k];
                    for (std::size_t i = 0; i < layer.size(); ++i) {
                        glUniform1f(uLevel, neuronLevel(point, state, k, i));
                        draw(sphereMesh, layer[i].model(), layer[i].color);
                    }
                }
                glow.draw(projection * view, height);
            }

            // Подробный заголовок сохраняем для режима без панели.
            std::ostringstream info;
            info << "Neuro3D | XOR " << (surfaceView ? "Surface" : spatial ? "3D" : "Flat")
                 << (surfaceView ? "" : changes ? " Changes" : " Weights");
            if (previewInitial) {
                info << " BEFORE 0 (live " << training.epoch << ")";
            } else {
                info << (training.running ? " Run " : epoch == Training::limit ? " Done " : " Pause ")
                     << epoch << "/" << Training::limit << " @" << training.speed;
            }
            if (!surfaceView || showProbe) {
                if (pulse.active) info << (pulse.loop ? " | Loop" : " | Pulse");
                info << " | (" << point.x << "," << point.y << ") Target " << point.label
                     << " Pred " << int(state.p >= 0.5)
                     << std::fixed << std::setprecision(6) << " p=" << state.p;
            }
            if (!surfaceView && changes)
                info << " | abs(dw)>=0.5: " << changedLinks << "/" << spatialGraph.links.size();
            info << std::fixed << std::setprecision(4) << " | BCE " << metrics.loss
                 << std::setprecision(1) << " Train " << 100.0 * metrics.accuracy << "%";
            if (surfaceView) {
                info << " | Grid: " << gridSide << "x" << gridSide;
                if (showPoints) info << " | Samples: " << training.data.size();
                else info << " | P: samples";
                info << " | Tab: network";
            } else {
                info << " | Links: " << drawnLinks << " | " << (showLinks ? groupNames[linkGroup] : "Hidden")
                     << (strongOnly ? (changes ? " |dw|>=0.5" : " |w|>=0.5") : "");
            }
            const std::string title = panelVisible ? "Neuro3D  |  XOR  |  F1: интерфейс" : info.str();
            if (title != lastTitle) {
                glfwSetWindowTitle(window, title.c_str());
                lastTitle = title;
            }
        }
        endPanel(changedLinks, drawnLinks);
        if (width > 0 && height > 0) glfwSwapBuffers(window);
#ifdef NEURO_BENCH
        bench.end(window);
#else
        // Обучение продвигается и без ввода. На паузе не тратим ресурсы на пустые кадры.
        if (pulse.active) glfwWaitEventsTimeout(1.0 / 120.0);
        else if (training.running) glfwWaitEventsTimeout(1.0 / (panelVisible ? 120 : training.speed));
        else if (panelVisible) glfwWaitEventsTimeout(0.08);
        else glfwWaitEvents();
#endif
    }
    glDeleteProgram(program);
}
}

int main() {
    using namespace app;
    glfwSetErrorCallback([](int code, const char* text) {
        std::cerr << "GLFW " << code << ": " << text << '\n';
    });
#if defined(NEURO_BENCH) && defined(NEURO_HEADLESS)
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_NULL);
#endif
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    int windowWidth = 1240, windowHeight = 720;
    if (auto* monitor = glfwGetPrimaryMonitor()) {
        int x, y, w, h;
        glfwGetMonitorWorkarea(monitor, &x, &y, &w, &h);
        windowWidth = std::clamp(w - 40, 820, windowWidth);
        windowHeight = std::clamp(h - 58, 480, windowHeight);
    }
#ifdef NEURO_BENCH
    windowWidth = 1120;
    windowHeight = 660;
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
#endif
    GLFWwindow* window = glfwCreateWindow(windowWidth, windowHeight, "Neuro3D", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
#ifndef NEURO_BENCH
    glfwSetWindowSizeLimits(window, 820, 480, GLFW_DONT_CARE, GLFW_DONT_CARE);
#endif
    glfwMakeContextCurrent(window);
    int status = 0;
    try {
        if (!gladLoadGL(glfwGetProcAddress) || !GLAD_GL_VERSION_3_3)
            throw std::runtime_error("OpenGL 3.3 Core required");
        std::cout << "OpenGL: " << glGetString(GL_VERSION)
                  << "\nRenderer: " << glGetString(GL_RENDERER) << std::endl;
#ifdef NEURO_BENCH
        glfwSwapInterval(0);
#else
        glfwSwapInterval(1);
#endif
#ifndef NEURO_BENCH
        glfwSetKeyCallback(window, onKey);
        glfwSetScrollCallback(window, onScroll);
        glfwSetMouseButtonCallback(window, onButton);
        glfwSetCursorPosCallback(window, onCursor);
        glfwSetWindowFocusCallback(window, [](GLFWwindow*, int focused) {
            if (!focused) {
                dragButton = -1;
                previewInitial = false;
            }
        });
#endif
        initPanel(window);
#ifdef NEURO_BENCH
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouse;
#endif
        runScene(window);
    } catch (const std::exception& e) {
        std::cerr << "Graphics error: " << e.what() << '\n';
        status = 1;
    }
    shutdownPanel();
    glfwDestroyWindow(window);
    glfwTerminate();
    return status;
}
