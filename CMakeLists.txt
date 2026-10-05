cmake_minimum_required(VERSION 3.20)

project(TrackNote)

set(CMAKE_CXX_STANDARD 17)

add_subdirectory(libraries/glfw)

add_executable(TrackNote
        src/main.cpp

        src/input/InputManager.cpp
        src/input/InputManager.h

        libraries/imgui/imgui.cpp
        libraries/imgui/imgui_draw.cpp
        libraries/imgui/imgui_tables.cpp
        libraries/imgui/imgui_widgets.cpp

        libraries/imgui/backends/imgui_impl_glfw.cpp
        libraries/imgui/backends/imgui_impl_opengl3.cpp
)

target_include_directories(TrackNote PRIVATE
        libraries/imgui
        libraries/imgui/backends
)

find_package(OpenGL REQUIRED)

target_link_libraries(TrackNote PRIVATE
        glfw
        OpenGL::GL
)