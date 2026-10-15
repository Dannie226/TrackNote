cmake_minimum_required(VERSION 3.20)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(TrackNote)

add_subdirectory(libraries/glfw)
add_subdirectory(libraries/imgui)
add_subdirectory(libraries/glad)

add_executable(TrackNote
        src/main.cpp

        src/input/InputManager.cpp
        src/input/InputManager.h
        src/drawing/DrawingController.cpp
        src/drawing/DrawingController.h
        src/WindowsTrackpad/WindowsTouchpadReader.cpp
        src/WindowsTrackpad/WindowsTouchpadReader.h
        src/Input/GlfwMouseBackend.h
        src/WindowsTrackpad/WindowsTouchpadBackend.h
)

target_include_directories(TrackNote PRIVATE
    $<TARGET_PROPERTY:glfw,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:glad,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:imgui,INTERFACE_INCLUDE_DIRECTORIES>
)

target_link_libraries(TrackNote PRIVATE
        glfw
        imgui
        glad
        hid
        comctl32
)

if (CMAKE_SYSTEM_NAME STREQUAL Linux)
        add_subdirectory(src/LinuxDrawing/poll)
endif()
