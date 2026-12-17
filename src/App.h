#pragma once

#include "ForwardPulse.h"
#include "Training.h"

struct GLFWwindow;

namespace app {
// Общее состояние двух сцен. Камеры и объекты OpenGL остаются в Graphics.cpp.
inline Training training;
inline const Network initial = training.net;
inline const Metrics initialMetrics = training.metrics;
inline ForwardPulse pulse;
inline bool surfaceView = false, topView = false, surfaceWire = false;
inline bool showPoints = false, showProbe = false;
inline unsigned gridSide = 50;
inline bool changes = true, previewInitial = false, strongOnly = false;
inline bool wireframe = false, showLinks = true, spatial = true;
inline int linkGroup = 0;

// Размеры интерфейса задаются в координатах окна GLFW.
inline bool panelVisible = true;
constexpr int sidebar = 338, header = 62, footer = 50;

void command(int key, int action);
void selectProbe(int index);
void initPanel(GLFWwindow* window);
void beginPanel();
void endPanel(std::size_t changedLinks, int drawnLinks);
void shutdownPanel();
}
