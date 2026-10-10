#include "./App.hpp"

#include "imgui.h"

void DrawEditorScreen(App& app) {
    const NoteSummary* note = app.library.FindNote(app.openNoteId);
    if (ImGui::Button("< Library") || !note) {
        app.screen = Screen::Library;
        return;
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(note->title.c_str());
    ImGui::Separator();

    // TODO: draw the note's strokes here
    ImVec2 min = ImGui::GetCursorScreenPos();
    ImVec2 size = ImGui::GetContentRegionAvail();
    ImGui::GetWindowDrawList()->AddRectFilled(
        min, ImVec2(min.x + size.x, min.y + size.y), IM_COL32_WHITE);
}
