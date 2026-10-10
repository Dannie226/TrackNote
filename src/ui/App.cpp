#include "./App.hpp"

#include "imgui.h"

#include <ctime>

App::App() : now(std::time(nullptr)) {
    source = std::make_unique<MockNoteSource>(now);
    library.Load(*source);
}

void App::OpenNote(const std::string& id) {
    library.MarkOpened(id, now);
    openNoteId = id;
    screen = Screen::Editor;
}

void App::Frame() {
    now = std::time(nullptr);

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);

    switch (screen) {
    case Screen::Library:
        DrawLibraryScreen(*this);
        break;
    case Screen::Editor:
        DrawEditorScreen(*this);
        break;
    }

    ImGui::End();
}
