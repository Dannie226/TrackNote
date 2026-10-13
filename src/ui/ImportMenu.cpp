#include "./ImportMenu.hpp"

#include "imgui.h"

void DrawImportMenu(ImportController& importer, const std::string& noteId,
                    const ScreenRect& canvas, char* pathBuffer,
                    size_t pathBufferSize) {
    if (ImGui::Button("Import")) {
        ImGui::OpenPopup("import");
    }
    if (ImGui::BeginPopup("import")) {
        ImGui::TextDisabled("PNG, JPEG, GIF, PDF or SVG file path");
        ImGui::SetNextItemWidth(360.0f);
        bool enter = ImGui::InputText("##path", pathBuffer, pathBufferSize,
                                      ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        bool add = ImGui::Button("Add") || enter;
        if (add && pathBuffer[0] != '\0') {
            if (importer.Import(noteId, pathBuffer, canvas)) {
                pathBuffer[0] = '\0';
                ImGui::CloseCurrentPopup();
            }
        }
        if (ImGui::MenuItem("Remove last image")) {
            importer.RemoveLast(noteId);
        }
        ImGui::EndPopup();
    }
    if (!importer.GetMessage().empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", importer.GetMessage().c_str());
    }
}
