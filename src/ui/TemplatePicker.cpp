#include "ui/TemplatePicker.hpp"

#include "ui/App.hpp"
#include "ui/PageBackground.hpp"
#include "ui/Widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>

static const char* kPopup = "New Note##templates";
static const char* kSavePopup = "Save as Template";
static const char* kCategories[] = {"Basic", "Structured", kMyTemplates};
// The part of a note a preview shows, about what the editor shows
static const Vector2 kPreviewArea = Vector2(1088, 640);

static void LoadTemplates(App& app) {
    TemplatesUi& ui = app.templatesUi;
    ui.templates = app.templates.List();
    for (Template& t : ui.templates) {
        auto picked = ui.lines.find(t.id);
        if (t.lines > 0 && picked != ui.lines.end()) {
            t.lines = picked->second;
        }
    }
    ui.previews.clear();
    ui.backgrounds.clear();
    ui.renaming.clear();
    ui.deleting.clear();
    for (const Template& t : ui.templates) {
        NoteSummary note;
        app.templates.Load(t, note, ui.previews[t.id]);
        ui.backgrounds[t.id] = note.background;
    }
}

void OpenTemplatePicker(App& app) {
    LoadTemplates(app);
    app.templatesUi.error.clear();
    ImGui::OpenPopup(kPopup);
}

// Rename and Delete under one of the user's templates. Delete asks first
static void DrawTemplateActions(App& app, const Template& t) {
    TemplatesUi& ui = app.templatesUi;
    if (ui.renaming == t.id) {
        if (ui.focusName) {
            ImGui::SetKeyboardFocusHere();
            ui.focusName = false;
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##name", ui.name, sizeof(ui.name),
                             ImGuiInputTextFlags_EnterReturnsTrue)) {
            Template renamed = t;
            if (app.templates.Rename(renamed, ui.name)) {
                ui.reload = true;
            } else {
                ui.error = "That name is blank, taken or can't be a file name";
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ui.renaming.clear();
        }
        return;
    }
    ImGui::TextUnformatted(t.name.c_str());
    if (ui.deleting == t.id) {
        if (ImGui::SmallButton("Delete it")) {
            if (app.templates.Delete(t)) {
                ui.reload = true;
            } else {
                ui.error = "Couldn't delete \"" + t.name + "\"";
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Keep")) {
            ui.deleting.clear();
        }
        return;
    }
    if (ImGui::SmallButton("Rename")) {
        ui.renaming = t.id;
        ui.focusName = true;
        ui.deleting.clear();
        snprintf(ui.name, sizeof(ui.name), "%s", t.name.c_str());
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Delete")) {
        ui.deleting = t.id;
        ui.renaming.clear();
    }
}

// How many lines the notes area has, for templates like Cornell notes.
// The preview is drawn again with the new count
static void DrawLineCount(App& app, Template& t) {
    TemplatesUi& ui = app.templatesUi;
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderInt("##lines", &t.lines, kMinLines, kMaxLines,
                         "%d lines")) {
        ui.lines[t.id] = t.lines;
        ui.previews.erase(t.id);
        NoteSummary note;
        app.templates.Load(t, note, ui.previews[t.id]);
    }
    ImGui::SetItemTooltip("Lines in the notes area");
}

// A page-shaped preview, then the name. Returns true when clicked
static bool DrawTemplateTile(App& app, Template& t, float width) {
    TemplatesUi& ui = app.templatesUi;
    float previewHeight = width * kPreviewArea.y / kPreviewArea.x * 0.8f;
    // Padding, the preview, then a line of text, and the user's get
    // their buttons under it
    const ImGuiStyle& style = ImGui::GetStyle();
    float height = 20 + previewHeight + style.ItemSpacing.y +
                   ImGui::GetTextLineHeightWithSpacing();
    if (!t.builtIn || t.lines > 0) {
        height += ImGui::GetFrameHeightWithSpacing();
    }
    ImGui::PushID(t.id.c_str());
    ui::BeginTile("##tile", ImVec2(width, height));
    ImVec2 min = ImGui::GetCursorScreenPos();
    ImVec2 size(ImGui::GetContentRegionAvail().x, previewHeight);
    ImVec2 max(min.x + size.x, min.y + size.y);
    ImGui::Dummy(size);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, PaperColor(), 4);
    const Canvas& canvas = ui.previews[t.id];
    if (canvas.pageCount() > 0) {
        DrawPagePreview(draw, min, max, canvas.page(0), kPreviewArea,
                        ui.backgrounds[t.id]);
    }
    draw->AddRect(min, max, Palette::CardBorder, 4);
    if (t.builtIn) {
        ImGui::TextUnformatted(t.name.c_str());
        if (t.lines > 0) {
            DrawLineCount(app, t);
        }
    } else {
        DrawTemplateActions(app, t);
    }
    // A click while renaming or deleting is for that, not to make a note
    bool clicked = ui::EndTile() && ui.renaming.empty() && ui.deleting.empty();
    ImGui::PopID();
    return clicked;
}

// One category's templates in a grid as wide as the window
static const Template* DrawCategory(App& app, const char* category) {
    TemplatesUi& ui = app.templatesUi;
    ImGui::SeparatorText(category);
    std::vector<Template*> shown;
    for (Template& t : ui.templates) {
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
        for (Template* t : shown) {
            ImGui::TableNextColumn();
            if (DrawTemplateTile(app, *t, ImGui::GetContentRegionAvail().x)) {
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
    // Esc while renaming only stops the rename
    bool renaming = !ui.renaming.empty();
    float footer = ImGui::GetFrameHeightWithSpacing() * 2;
    ImGui::BeginChild("##templates", ImVec2(0, -footer));
    const Template* picked = nullptr;
    for (const char* category : kCategories) {
        if (const Template* t = DrawCategory(app, category)) {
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
    if (ImGui::Button("Cancel") ||
        (ImGui::IsKeyPressed(ImGuiKey_Escape) && !renaming)) {
        ImGui::CloseCurrentPopup();
    }
    // After the grid, which points into the list
    if (ui.reload) {
        ui.reload = false;
        ui.error.clear();
        LoadTemplates(app);
    }
    ImGui::EndPopup();
}

void OpenSaveTemplate(App& app, const std::string& title) {
    TemplatesUi& ui = app.templatesUi;
    snprintf(ui.name, sizeof(ui.name), "%s", title.c_str());
    ui.error.clear();
    ImGui::OpenPopup(kSavePopup);
}

void DrawSaveTemplate(App& app, const NoteSummary& note,
                      const UndoTree& tree) {
    TemplatesUi& ui = app.templatesUi;
    if (!ImGui::BeginPopupModal(kSavePopup, nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize |
                                    ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }
    ImGui::TextUnformatted("New notes made from it start with this note's "
                           "pages and background");
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(320);
    bool enter = ImGui::InputText("Name", ui.name, sizeof(ui.name),
                                  ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::Button("Save") || enter) {
        Template saved = app.templates.Save(ui.name, note, tree);
        if (saved.id.empty()) {
            ui.error = "That name is blank, taken or can't be a file name";
        } else {
            ui.saved = saved.name;
            ui.savedUntil = ImGui::GetTime() + 4;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup();
    }
    if (!ui.error.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           "%s", ui.error.c_str());
    }
    ImGui::EndPopup();
}
