#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <Inter400Regular.h>
#include <Inter700Bold.h>
#include "App.h"
#include <stdexcept>

#include <cstdio>
#include <vector>

namespace app {
namespace {
namespace ui = ImGui;
constexpr ImU32 bg = IM_COL32(15, 23, 39, 255);
constexpr ImU32 side = IM_COL32(18, 28, 46, 255);
constexpr ImU32 line = IM_COL32(44, 60, 83, 255);
constexpr ImU32 text = IM_COL32(237, 244, 255, 255);
constexpr ImU32 muted = IM_COL32(158, 177, 201, 255);
constexpr ImU32 aqua = IM_COL32(61, 224, 206, 255);
constexpr ImU32 orange = IM_COL32(255, 151, 77, 255);
constexpr ImU32 blue = IM_COL32(81, 163, 255, 255);
constexpr int flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav;
ImFont *regular, *bold, *small, *brand;
std::vector<ImVec2> losses;

void press(int key) { command(key, GLFW_PRESS); }

void label(float x, float y, const char* str, ImU32 color = text, ImFont* font = nullptr) {
    if (!font) font = regular;
    const auto origin = ui::GetWindowPos();
    ui::GetWindowDrawList()->AddText(font, font->FontSize,
        {origin.x + x, origin.y + y - ui::GetScrollY()}, color, str);
}

void box(float x, float y, float w, float h, ImU32 color, float r = 0) {
    auto p = ui::GetWindowPos();
    p.x += x;
    p.y += y - ui::GetScrollY();
    ui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + h}, color, r);
}

void hint(const char* explanation) {
    if (ui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ui::SetTooltip("%s", explanation);
}

enum Kind { Normal, Selected, Primary };
bool button(float x, float y, float w, const char* caption, Kind kind = Normal, float h = 32) {
    ui::SetCursorPos({x, y});
    if (kind != Normal) {
        const bool start = kind == Primary;
        ui::PushStyleColor(ImGuiCol_Button, start ? aqua : IM_COL32(25, 73, 84, 255));
        ui::PushStyleColor(ImGuiCol_ButtonHovered, start ? IM_COL32(93, 241, 220, 255) : IM_COL32(30, 94, 103, 255));
        ui::PushStyleColor(ImGuiCol_ButtonActive, start ? IM_COL32(43, 185, 171, 255) : IM_COL32(22, 111, 116, 255));
        ui::PushStyleColor(ImGuiCol_Text, start ? bg : aqua);
    }
    const bool clicked = ui::Button(caption, {w, h});
    if (kind != Normal) ui::PopStyleColor(4);
    return clicked;
}

void toggle(float x, float y, const char* name, bool enabled, int key) {
    ui::SetCursorPos({x, y});
    if (ui::Checkbox(name, &enabled)) press(key);
}

void bar(const char* id, float x, float y, float w, float h, ImU32 color, bool scroll = false) {
    ui::SetNextWindowPos({x, y});
    ui::SetNextWindowSize({w, h});
    ui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ui::PushStyleColor(ImGuiCol_WindowBg, color);
    ui::Begin(id, nullptr, scroll ? flags & ~ImGuiWindowFlags_NoScrollbar : flags);
    ui::PopStyleColor();
    ui::PopStyleVar();
}

void sceneHeader(float w) {
    bar("##heading", 0, 0, w, header, bg);
    box(0, header - 1, w, 1, line);
    // Небольшой знак из четырёх связанных узлов.
    auto* list = ui::GetWindowDrawList();
    const ImVec2 a(21, 31), b(34, 20), c(34, 42), d(47, 31);
    for (auto v : {b, c}) {
        list->AddLine(a, v, aqua, 1.8f);
        list->AddLine(d, v, aqua, 1.8f);
    }
    for (auto v : {a, b, c, d}) list->AddCircleFilled(v, 4, aqua);
    label(59, 18, "Neuro3D", text, brand);
    if (w >= 650) {
        box(171, 20, 1, 23, line);
        char networkSize[64];
        std::snprintf(networkSize, sizeof(networkSize), "XOR    /    2 – %zu – %zu – 1", Network::H, Network::H);
        label(188, 23, networkSize, muted, small);
    }
    if (button(w - 313, 14, 108, "Нейросеть", surfaceView ? Normal : Selected, 34) && surfaceView)
        press(GLFW_KEY_TAB);
    if (button(w - 199, 14, 134, "Поверхность", surfaceView ? Selected : Normal, 34) && !surfaceView)
        press(GLFW_KEY_TAB);
    if (button(w - 56, 14, 40, "F1", Normal, 34)) press(GLFW_KEY_F1);
    hint("Скрыть интерфейс. Для возврата нажмите F1");
    ui::End();
}

void sceneFooter(float w, float h) {
    bar("##legend", 0, h - footer, w, footer, bg);
    box(0, 0, w, 1, line);
    const bool wide = w > 690;
    const char* first = surfaceView ? "Класс 0" : changes ? "Вес вырос" : "Вес > 0";
    const char* second = surfaceView ? "Класс 1" : changes ? "Вес снизился" : "Вес < 0";
    box(18, 20, 10, 10, surfaceView ? blue : changes ? aqua : IM_COL32(48, 212, 255, 255), 5);
    label(36, 17, first, muted, small);
    box(128, 20, 10, 10, changes || surfaceView ? orange : IM_COL32(255, 97, 61, 255), 5);
    label(146, 17, second, muted, small);
    if (wide) label(w - 296, 17, "Ракурс", muted, small);
    for (int i = 0; i < 3; ++i) {
        const char* names[] = {"1", "2", "3"};
        if (button(w - 226 + i * 41, 10, 35, names[i], Normal, 30)) press(GLFW_KEY_1 + i);
    }
    if (button(w - 100, 10, 84, "Сброс R", Normal, 30)) press(GLFW_KEY_R);
    hint("Исходный ракурс и настройки вида. Обучение сохраняется");
    ui::End();
}

// Ось X — эпохи 0…800, ось Y — BCE от нуля до начальной ошибки.
void lossPlot(float x, float y, float w, float h) {
    box(x, y, w, h, bg, 6);
    auto* draw = ui::GetWindowDrawList();
    auto origin = ui::GetWindowPos();
    origin.x += x + 7;
    origin.y += y + h - 7 - ui::GetScrollY();
    w -= 14;
    h -= 14;
    for (int i = 1; i < 4; ++i) {
        const float u = origin.x + i * w / 4;
        draw->AddLine({u, origin.y - h}, {u, origin.y}, line);
    }
    ImVec2 prev;
    for (const auto& m : losses) {
        const ImVec2 p(origin.x + w * m.x / Training::limit,
                       origin.y - h * std::clamp(m.y / float(initialMetrics.loss), 0.0f, 1.0f));
        if (m.x > 0) {
            draw->AddQuadFilled(prev, p, {p.x, origin.y}, {prev.x, origin.y}, IM_COL32(30, 183, 172, 43));
            draw->AddLine(prev, p, aqua, 2);
        }
        prev = p;
    }
    if (!losses.empty()) draw->AddCircleFilled(prev, 3.5f, aqua);
    ui::SetCursorPos({x, y});
    ui::Dummy({w + 14, h + 14});
    hint("Ошибка BCE по эпохам от 0 до 800. Чем ниже, тем лучше");
}

void recordLoss() {
    if (losses.empty() || training.epoch < losses.back().x) {
        losses.clear();
        losses.emplace_back(0, float(initialMetrics.loss));
    }
    if (training.epoch > losses.back().x)
        losses.emplace_back(float(training.epoch), float(training.metrics.loss));
}

void trainingSection(bool compact) {
    const bool done = training.epoch >= Training::limit;
    label(18, 16, "Обучение", text, bold);
    const ImU32 stateColor = training.running || done ? aqua : orange;
    const char* status = training.running ? "Идёт" : done ? "Готово" : "Пауза";
    box(248, 23, 8, 8, stateColor, 4);
    label(263, 18, status, stateColor, small);
    char str[64];
    std::snprintf(str, sizeof(str), "Эпоха   %d / %d", training.epoch, Training::limit);
    label(18, 51, str, muted);
    std::snprintf(str, sizeof(str), "%d эпох/с", training.speed);
    label(237, 52, str, muted, small);
    box(18, 78, 296, 5, line, 3);
    if (training.epoch > 0) box(18, 78, 296.0f * training.epoch / Training::limit, 5, aqua, 3);
    if (button(18, 97, 124, done ? "Заново" : training.running ? "Пауза" : "Старт", Primary, 36)) {
        if (done) press(GLFW_KEY_T);
        press(GLFW_KEY_SPACE);
    }
    ui::BeginDisabled(done);
    if (button(149, 97, 73, "Шаг", Normal, 36)) press(GLFW_KEY_N);
    hint("Остановить обучение и выполнить одну эпоху (N)");
    ui::EndDisabled();
    if (button(229, 97, 85, "Сброс", Normal, 36)) press(GLFW_KEY_T);
    hint("Вернуть сеть к эпохе 0 (T)");
    label(18, 149, "Темп", muted, small);
    int i = 0;
    for (int speed : {5, 10, 20, 40, 80}) {
        std::snprintf(str, sizeof(str), "%d##rate", speed);
        if (button(69 + 50 * i++, 143, 45, str, speed == training.speed ? Selected : Normal, 29))
            training.speed = speed;
    }
    const int shift = compact ? 10 : 0;
    label(18, 191 - shift, "Ошибка BCE", muted, small);
    label(175, 191 - shift, "Точность (обуч.)", muted, small);
    std::snprintf(str, sizeof(str), "%.4f", training.metrics.loss);
    label(18, 212 - shift, str, text, brand);
    std::snprintf(str, sizeof(str), "%.1f %%", 100.0 * training.metrics.accuracy);
    label(175, 212 - shift, str, text, brand);
    recordLoss();
    lossPlot(18, compact ? 234 : 247, 296, compact ? 38 : 61);
}

// Как на карте поверхности, положительное направление Y идёт вверх.
// Это схема истинных классов XOR, поэтому цвета четвертей фиксированы.
void probeSection(float top) {
    label(18, top + 4, "Контрольная точка", text, bold);
    if (button(235, top, 36, "<", Normal, 28)) press(GLFW_KEY_LEFT);
    if (button(278, top, 36, ">", Normal, 28)) press(GLFW_KEY_RIGHT);
    for (int i = 0; i < 4; ++i) {
        const Sample& q = training.probes[i];
        const float x = 18 + (q.x > 0 ? 51 : 0), y = top + 43 + (q.y < 0 ? 51 : 0);
        ui::PushID(i);
        ui::SetCursorPos({x, y});
        if (ui::InvisibleButton("##point", {49, 49})) selectProbe(i);
        const ImU32 color = q.label ? orange : blue;
        box(x, y, 49, 49, (color & 0x00ffffff) | (ui::IsItemHovered() ? 0x58000000 : 0x30000000), 5);
        auto* draw = ui::GetWindowDrawList();
        const auto center = ui::GetItemRectMin();
        const ImVec2 pos(center.x + 24, center.y + 24);
        draw->AddCircleFilled(pos, 5.5f, color);
        if (training.selected == i) draw->AddCircle(pos, 11, text, 24, 2);
        if (ui::IsItemHovered()) ui::SetTooltip("x = %.1f,  y = %.1f   /   Класс %d", q.x, q.y, q.label);
        ui::PopID();
    }
    const auto& q = training.probe();
    const double p = (previewInitial ? initial : training.net).forward(q.x, q.y).p;
    const int predicted = int(p >= 0.5);
    char str[96];
    std::snprintf(str, sizeof(str), "x = %.1f     y = %.1f", q.x, q.y);
    label(136, top + 42, str);
    label(136, top + 68, "Верный класс", muted, small);
    label(266, top + 68, q.label ? "1" : "0", text, small);
    const auto answer = predicted == q.label ? aqua : orange;
    label(136, top + 90, "Ответ сети", answer, small);
    label(266, top + 90, predicted ? "1" : "0", answer, small);
    std::snprintf(str, sizeof(str), "P(1) = %.6f", p);
    label(136, top + 117, str);
    if (!surfaceView) {
        ui::BeginDisabled(previewInitial);
        if (button(18, top + 158, 144, "Импульс   F", pulse.active && !pulse.loop ? Selected : Normal)) press(GLFW_KEY_F);
        hint("Поставить обучение на паузу и показать прямой проход");
        if (button(170, top + 158, 144, pulse.loop ? "Стоп   A" : "Повтор   A", pulse.loop ? Selected : Normal))
            press(GLFW_KEY_A);
        ui::EndDisabled();
    } else {
        toggle(18, top + 160, "Отметить на поверхности", showProbe, GLFW_KEY_Q);
    }
}

void viewSection(float top) {
    label(18, top + 2, surfaceView ? "Поверхность" : "Связи", text, bold);
    if (surfaceView) {
        unsigned i = 0;
        for (unsigned n : {25u, 50u, 100u}) {
            char str[40];
            std::snprintf(str, sizeof(str), "%u × %u", n, n);
            if (button(18 + i++ * 101, top + 36, 94, str, n == gridSide ? Selected : Normal)) gridSide = n;
        }
        toggle(18, top + 81, "Выборка", showPoints, GLFW_KEY_P);
        toggle(174, top + 81, "Каркас", surfaceWire, GLFW_KEY_W);
        char str[96];
        std::snprintf(str, sizeof(str), "%u вершин    /    %u треугольников", gridSide * gridSide,
                      2 * (gridSide - 1) * (gridSide - 1));
        label(18, top + 122, str, muted, small);
    } else {
        toggle(197, top, "Видимы", showLinks, GLFW_KEY_L);
        if (button(18, top + 36, 144, "Изменения", changes ? Selected : Normal) && !changes) press(GLFW_KEY_D);
        if (button(170, top + 36, 144, "Веса", changes ? Normal : Selected) && changes) press(GLFW_KEY_D);
        toggle(18, top + 79, changes ? "|Δw| ≥ 0,5" : "|w| ≥ 0,5", strongOnly, GLFW_KEY_H);
        toggle(174, top + 79, "Каркас", wireframe, GLFW_KEY_W);
        const char* names[] = {"Все слои", "Вход – 1", "1 – 2", "2 – выход"};
        if (button(18, top + 115, 190, names[linkGroup])) press(GLFW_KEY_B);
        hint("Сменить группу связей (B)");
        if (button(215, top + 115, 99, spatial ? "3D" : "Плоский")) press(GLFW_KEY_V);
        hint("Изменить расположение нейронов (V)");
    }
    ui::SetCursorPos({18, top + 149});
    ui::Dummy({1, 5});
}

void drawPanel() {
    const auto size = ui::GetIO().DisplaySize;
    if (size.x <= sidebar || size.y <= header + footer) return;
    const float scene = size.x - sidebar;
    sceneHeader(scene);
    sceneFooter(scene, size.y);
    bar("##controls", scene, 0, sidebar, size.y, side, true);
    const bool compact = size.y < 710;
    box(18, compact ? 281 : 323, 296, 1, line);
    box(18, compact ? 487 : 540, 296, 1, line);
    trainingSection(compact);
    probeSection(compact ? 289 : 335);
    viewSection(compact ? 495 : 553);
    ui::End();
    if (previewInitial) {
        auto* draw = ui::GetForegroundDrawList();
        draw->AddText(bold, bold->FontSize, {18, header + 14}, orange, "Сравнение с эпохой 0");
    }
}
}

void initPanel(GLFWwindow* window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    // Диапазоны Inter для русского текста, знаков сравнения и греческой дельты.
    static const ImWchar glyphs[] = {0x20,0xff, 0x394,0x394, 0x400,0x45f,
                                     0x2013,0x2014, 0x2265,0x2265, 0};
    auto font = [&](bool heavy, float size) {
        return io.Fonts->AddFontFromMemoryCompressedTTF(
            heavy ? Inter700Bold_compressed_data : Inter400Regular_compressed_data,
            heavy ? Inter700Bold_compressed_size : Inter400Regular_compressed_size, size, nullptr, glyphs);
    };
    regular = font(false, 18);
    small = font(false, 16);
    bold = font(true, 20);
    brand = font(true, 25);
    auto& style = ui::GetStyle();
    style.WindowPadding = {9, 6};
    style.WindowBorderSize = 0;
    style.FramePadding = {4, 4};
    style.FrameRounding = 6;
    style.ScrollbarSize = 8;
    style.Colors[ImGuiCol_Text] = ui::ColorConvertU32ToFloat4(text);
    style.Colors[ImGuiCol_Button] = style.Colors[ImGuiCol_FrameBg] = ImVec4(0.13f,0.19f,0.28f,1);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.19f,0.29f,0.40f,1);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.12f,0.34f,0.39f,1);
    style.Colors[ImGuiCol_CheckMark] = ui::ColorConvertU32ToFloat4(aqua);

    if (!ImGui_ImplGlfw_InitForOpenGL(window, true) || !ImGui_ImplOpenGL3_Init("#version 330 core"))
        throw std::runtime_error("ImGui initialization failed");
}
void shutdownPanel() {
    if (!ImGui::GetCurrentContext()) return;
    if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplOpenGL3_Shutdown();
    if (ImGui::GetIO().BackendPlatformUserData) ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}
void beginPanel() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    if (panelVisible) drawPanel();
    else recordLoss();
}
void endPanel(std::size_t changedLinks, int drawnLinks) {
    if (panelVisible && !surfaceView && ImGui::GetIO().DisplaySize.x - sidebar >= 832) {
        char str[72];
        if (changes && !strongOnly && linkGroup == 0 && showLinks)
            std::snprintf(str, sizeof(str), "|Δw| ≥ 0,5     %zu / %d", changedLinks, drawnLinks);
        else
            std::snprintf(str, sizeof(str), "Видно связей    %d", drawnLinks);
        ui::GetForegroundDrawList()->AddText(small, small->FontSize, {365, 23}, muted, str);
    }
    ImGui::Render();
    if (panelVisible) ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
}
