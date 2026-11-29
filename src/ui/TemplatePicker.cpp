#include "ui/TemplatePicker.hpp"

#include "ui/App.hpp"
#include "ui/Widgets.hpp"

#include "imgui.h"

#include <algorithm>

static const char* kPopup = "New Note##templates";
static const char* kCategories[] = {"Basic", "Structured", kMyTemplates};
// The part of a note a preview shows, about what the editor shows
static const Vector2 kPreviewArea = Vector2(1088, 640);

void OpenTemplatePicker(App& app) {
    TemplatesUi& ui = app.templatesUi;
    ui.templates = app.templates.List();
    ui.previews.clear();
    ui.backgrounds.clear();
    ui.error.clear();
    for (const Template& t : ui.templates) {
        NoteSummary note;
        app.templates.Load(t, note, ui.previews[t.id]);
        ui.backgrounds[t.id] = note.background;
    }
    ImGui::OpenPopup(kPopup);
}

// A page-shaped preview, then the name. Returns true when clicked
static bool DrawTemplateTile(TemplatesUi& ui, const Template& t,
                             float width) {
    float previewHeight = width * kPreviewArea.y / kPreviewArea.x * 0.8f;
    ImGui::PushID(t.id.c_str());
    ui::BeginTile("##tile", ImVec2(width, previewHeight + 56));
    ImVec2 min = ImGui::GetCursorScreenPos();
    ImVec2 size(ImGui::GetContentRegionAvail().x, previewHeight);
    ImVec2 max(min.x + size.x, min.y + size.y);
    ImGui::Dummy(size);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, IM_COL32_WHITE, 4);
    const Canvas& canvas = ui.previews[t.id];
    if (canvas.pageCount() > 0) {
        DrawPagePreview(draw, min, max, canvas.page(0), kPreviewArea,
                        ui.backgrounds[t.id]);
    }
    draw->AddRect(min, max, Palette::CardBorder, 4);
    ImGui::TextUnformatted(t.name.c_str());
    bool clicked = ui::EndTile();
    ImGui::PopID();
    return clicked;
}

// One category's templates in a grid as wide as the window
static const Template* DrawCategory(TemplatesUi& ui,
                                    const char* category) {
    ImGui::SeparatorText(category);
    std::vector<const Template*> shown;
    for (const Template& t : ui.templates) {
        if (t.category == category) {
            shown.push_back(&t);
        }
    }
    if (shown.empty()) {
        ImGui::TextDisabled("Save a note as a template from the editor's "
                            "Page menu and it shows here");
        return nullptr;
    }
    constexpr float kTileWidth = 200.0f;
    float spacing = ImGui::GetStyle().ItemSpacing.x;
    int columns = std::max(1, int((ImGui::GetContentRegionAvail().x + spacing) /
                                  (kTileWidth + spacing)));
    const Template* picked = nullptr;
    if (ImGui::BeginTable(category, columns)) {
        for (const Template* t : shown) {
            ImGui::TableNextColumn();
            if (DrawTemplateTile(ui, *t, ImGui::GetContentRegionAvail().x)) {
                picked = t;
            }
        }
        ImGui::EndTable();
    }
    return picked;
}

void DrawTemplatePicker(App& app) {
    TemplatesUi& ui = app.templatesUi;
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(view->Size.x * 0.7f, view->Size.y * 0.8f),
                             ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(kPopup, nullptr,
                                ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }
    ImGui::TextDisabled("Pick a template to start the note from");
    float footer = ImGui::GetFrameHeightWithSpacing() * 2;
    ImGui::BeginChild("##templates", ImVec2(0, -footer));
    const Template* picked = nullptr;
    for (const char* category : kCategories) {
        if (const Template* t = DrawCategory(ui, category)) {
            picked = t;
        }
        ImGui::Spacing();
    }
    ImGui::EndChild();

    if (picked) {
        if (app.NewNoteFromTemplate(*picked)) {
            ImGui::CloseCurrentPopup();
        } else {
            ui.error = "Couldn't make a note from \"" + picked->name + "\"";
        }
    }
    if (!ui.error.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           "%s", ui.error.c_str());
    }
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
