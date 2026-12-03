#include "./ExportMenu.hpp"
#include "./Icons.hpp"

#include "files/export/ExportPath.hpp"

#include "imgui.h"

void DrawExportMenu(ExportController& exporter, const std::string& title,
                    const std::string& defaultFolder,
                    const std::vector<Stroke>& strokes,
                    const ScreenRect& canvas, char* pathBuffer,
                    size_t pathBufferSize) {
    // A page with an arrow going out of it
    std::string label = std::string(Icon::FileOutput) + "  Export";
    if (ImGui::Button(label.c_str())) {
        ImGui::OpenPopup("export");
    }
    if (ImGui::BeginPopup("export")) {
        ImGui::TextDisabled("Folder to save in (empty for the default)");
        ImGui::SetNextItemWidth(360.0f);
        ImGui::InputText("##exportPath", pathBuffer, pathBufferSize);

        std::string folder = pathBuffer[0] != '\0' ? pathBuffer : defaultFolder;
        std::string name = SafeFileName(title);
        bool saved = true;
        bool done = false;
        if (ImGui::Button("PDF (vector)")) {
            saved = exporter.SavePdf(strokes, canvas,
                                     UniquePath(folder, name, ".pdf"));
            done = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("SVG (vector)")) {
            saved = exporter.SaveSvg(strokes, canvas,
                                     UniquePath(folder, name, ".svg"));
            done = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("PNG (image)")) {
            exporter.RequestPng(UniquePath(folder, name, ".png"));
            done = true;
        }
        if (done) {
            if (saved) {
                ImGui::CloseCurrentPopup();
            } else {
                ImGui::OpenPopup("Export failed.");
            }
        }

        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                                ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal("Export failed.", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {

            ImGui::TextWrapped("%s", exporter.GetMessage().c_str());
            ImGui::Spacing();
            if (ImGui::Button("OK", ImVec2(120.0f, 0.0f))) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::EndPopup();
    }
    if (!exporter.GetMessage().empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", exporter.GetMessage().c_str());
    }
}
