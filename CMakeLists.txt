cmake_minimum_required(VERSION 3.18)
project(Neuro3D LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Два исходных запуска первого этапа.
add_library(network STATIC src/Network.cpp src/Network.h)
target_include_directories(network PUBLIC src)
add_executable(Neuro3D src/main.cpp)
target_link_libraries(Neuro3D PRIVATE network)
enable_testing()
add_executable(NetworkTests tests/NetworkTests.cpp)
target_link_libraries(NetworkTests PRIVATE network)
add_test(NAME NetworkTests COMMAND NetworkTests)

# Архивы с исходниками уже лежат в проекте. Сеть для сборки не нужна.
set(deps "${CMAKE_CURRENT_BINARY_DIR}/deps")
foreach(lib glfw-3.4 glm-1.0.1 imgui-1.91.9b inter-font)
    if(NOT EXISTS "${deps}/${lib}")
        file(ARCHIVE_EXTRACT INPUT "${CMAKE_CURRENT_SOURCE_DIR}/vendor/${lib}.zip"
             DESTINATION "${deps}")
    endif()
endforeach()

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
if(UNIX AND NOT APPLE)
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory("${deps}/glfw-3.4" "${CMAKE_CURRENT_BINARY_DIR}/glfw" EXCLUDE_FROM_ALL)

add_library(glad STATIC vendor/glad/src/gl.c)
target_include_directories(glad PUBLIC vendor/glad/include)

# Интерфейс и два штатных бэкенда Dear ImGui.
set(gui "${deps}/imgui-1.91.9b")
add_library(imgui STATIC
    "${gui}/imgui.cpp" "${gui}/imgui_draw.cpp"
    "${gui}/imgui_widgets.cpp" "${gui}/imgui_tables.cpp"
    "${gui}/backends/imgui_impl_glfw.cpp" src/ImGuiOpenGL.cpp)
target_include_directories(imgui SYSTEM PUBLIC "${gui}")
target_compile_definitions(imgui PRIVATE GLFW_INCLUDE_NONE)
target_link_libraries(imgui PRIVATE glfw glad)

add_executable(Neuro3D_GL src/Graphics.cpp src/Panel.cpp)
target_include_directories(Neuro3D_GL PRIVATE "${deps}/inter-font")
target_include_directories(Neuro3D_GL SYSTEM PRIVATE "${deps}/glm-1.0.1")
target_link_libraries(Neuro3D_GL PRIVATE imgui glfw glad network)

# Проверяем математику связей без окна и графического драйвера.
add_executable(GeometryTests tests/GeometryTests.cpp)
target_include_directories(GeometryTests PRIVATE src)
target_include_directories(GeometryTests SYSTEM PRIVATE "${deps}/glm-1.0.1")
target_link_libraries(GeometryTests PRIVATE network)
add_test(NAME GeometryTests COMMAND GeometryTests)

foreach(target network Neuro3D NetworkTests Neuro3D_GL GeometryTests)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()

# Измерения изолированы от обычного запуска. По умолчанию тестовые варианты не строятся.
option(NEURO_STUDY "Build dedicated performance tests" OFF)
option(NEURO_HEADLESS "Use GLFW Null and Mesa for the benchmark" OFF)
option(NEURO_OPENMP "Parallelize dense grid prediction" ON)
if(NEURO_OPENMP)
    find_package(OpenMP QUIET COMPONENTS CXX)
    if(OpenMP_CXX_FOUND)
        target_link_libraries(network PRIVATE OpenMP::OpenMP_CXX)
    endif()
endif()
if(NEURO_STUDY)
    if(NOT NEURO_OPENMP OR NOT OpenMP_CXX_FOUND)
        message(FATAL_ERROR "Benchmark requires OpenMP support in the C++ compiler")
    endif()
    foreach(n 4 6 8)
        set(target Bench${n})
        add_executable(${target} src/Graphics.cpp src/Network.cpp src/Panel.cpp)
        target_include_directories(${target} PRIVATE src bench "${deps}/inter-font")
        target_include_directories(${target} SYSTEM PRIVATE "${deps}/glm-1.0.1")
        target_compile_definitions(${target} PRIVATE NEURO_BENCH=${n})
        target_link_libraries(${target} PRIVATE imgui glfw glad OpenMP::OpenMP_CXX)
        if(NEURO_HEADLESS)
            target_compile_definitions(${target} PRIVATE NEURO_HEADLESS)
        endif()
        if(MSVC)
            target_compile_options(${target} PRIVATE /utf-8 /W4)
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endforeach()
endif()
