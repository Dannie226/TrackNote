#include "./ExportMenu.hpp"

#include "files/export/ExportPath.hpp"

#include "imgui.h"

void DrawExportMenu(ExportController& exporter, const std::string& title,
                    const std::string& folder,
                    const std::vector<Stroke>& strokes,
                    const ScreenRect& canvas) {
    if (ImGui::Button("Export▶")) {
        ImGui::OpenPopup("export");
    }
    if (ImGui::BeginPopup("export")) {
        std::string name = SafeFileName(title);
        if (ImGui::MenuItem("PDF (vector)")) {
            exporter.SavePdf(strokes, canvas, UniquePath(folder, name, ".pdf"));
        }
        if (ImGui::MenuItem("SVG (vector)")) {
            exporter.SaveSvg(strokes, canvas, UniquePath(folder, name, ".svg"));
        }
        if (ImGui::MenuItem("PNG (image)")) {
            exporter.RequestPng(UniquePath(folder, name, ".png"));
        }
        ImGui::EndPopup();
    }
    if (!exporter.GetMessage().empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", exporter.GetMessage().c_str());
    }
}
