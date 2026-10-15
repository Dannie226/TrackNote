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
        src/input/GlfwMouseBackend.h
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
)

if (CMAKE_SYSTEM_NAME STREQUAL Linux)
        target_sources(TrackNote PRIVATE
                src/LinuxDrawing/LinuxDrawingBackend.hpp
        )
        target_compile_definitions(TrackNote PRIVATE TRACK_LINUX)
        add_subdirectory(src/LinuxDrawing/poll)
elseif (CMAKE_SYSTEM_NAME STREQUAL Windows)
        target_sources(TrackNote PRIVATE
                src/WindowsTrackpad/WindowsTouchpadReader.cpp
                src/WindowsTrackpad/WindowsTouchpadReader.h
                src/WindowsTrackpad/WindowsTouchpadBackend.h
        )

        target_compile_definitions(TrackNote PRIVATE TRACK_WINDOWS)
        target_link_libraries(TrackNote PRIVATE
                hid
                comctl32
        )
endif()
