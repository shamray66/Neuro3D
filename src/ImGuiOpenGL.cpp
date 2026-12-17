// Используем тот же загрузчик OpenGL, что и в сцене, в том числе в тестах Mesa.
#include <glad/gl.h>
#define IMGUI_IMPL_OPENGL_LOADER_CUSTOM
#include <backends/imgui_impl_opengl3.cpp>
