#include "./ImportMenu.hpp"
#include "./Icons.hpp"

#include "imgui.h"

void DrawImportMenu(ImportController& importer, const std::string& noteId,
                    const ScreenRect& canvas, const PageTarget& pages,
                    char* pathBuffer, size_t pathBufferSize) {
    // A page with an arrow coming in from off the page
    std::string label = std::string(Icon::FileInput) + "  Import";
    if (ImGui::Button(label.c_str())) {
        ImGui::OpenPopup("import");
    }
    if (ImGui::BeginPopup("import")) {
        ImGui::TextDisabled("PNG, JPEG, PDF or SVG file path");
        ImGui::SetNextItemWidth(360.0f);
        bool enter = ImGui::InputText("##path", pathBuffer, pathBufferSize,
                                      ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        bool add = ImGui::Button("Add") || enter;
        if (add && pathBuffer[0] != '\0') {
            if (importer.Import(noteId, pathBuffer, canvas, pages)) {
                pathBuffer[0] = '\0';
                ImGui::CloseCurrentPopup();
            } else {
                ImGui::OpenPopup("Import failed.");
            }
        }
        if (ImGui::MenuItem("Remove last import")) {
            importer.RemoveLast(noteId);
        }

        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                                ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal("Import failed.", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {

            ImGui::TextWrapped("%s", importer.GetMessage().c_str());
            ImGui::Spacing();
            if (ImGui::Button("OK", ImVec2(120.0f, 0.0f))) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::EndPopup();
    }
    if (!importer.GetMessage().empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", importer.GetMessage().c_str());
    }
}
