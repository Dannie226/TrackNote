#include "./App.hpp"

#include "imgui.h"

#include <algorithm>

static constexpr float kSidebarWidth = 210.0f;
static constexpr float kCardWidth = 220.0f;
static constexpr float kCardHeight = 140.0f;
static constexpr float kNameBarHeight = 34.0f;
static constexpr float kPad = 10.0f;

static const ImU32 kNameBarColor = IM_COL32(44, 52, 68, 255);
static const ImU32 kMutedText = IM_COL32(110, 116, 128, 255);

static std::string FormatAge(int64_t seconds) {
    if (seconds < 60) {
        return "just now";
    }
    if (seconds < 60 * 60) {
        return std::to_string(seconds / 60) + "m ago";
    }
    if (seconds < 24 * 60 * 60) {
        return std::to_string(seconds / (60 * 60)) + "h ago";
    }
    return std::to_string(seconds / (24 * 60 * 60)) + "d ago";
}

static std::string JoinTags(const NoteSummary& note) {
    std::string out;
    for (const std::string& tag : note.tags) {
        out += (out.empty() ? "" : ", ") + tag;
    }
    return out;
}

static void DrawNoteCard(App& app, const NoteSummary& note) {
    ImGui::PushID(note.id.c_str());
    ImVec2 min = ImGui::GetCursorScreenPos();
    ImVec2 max(min.x + kCardWidth, min.y + kCardHeight);
    if (ImGui::InvisibleButton("card", ImVec2(kCardWidth, kCardHeight))) {
        app.OpenNote(note.id);
    }
    bool hovered = ImGui::IsItemHovered();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    float barTop = max.y - kNameBarHeight;
    float lineHeight = ImGui::GetTextLineHeight();
    draw->AddRectFilled(min, max, IM_COL32(248, 249, 251, 255), 8.0f);
    draw->AddRectFilled(ImVec2(min.x, barTop), max, kNameBarColor, 8.0f,
                        ImDrawFlags_RoundCornersBottom);
    draw->AddRect(min, max,
                  hovered ? IM_COL32(80, 100, 230, 255)
                          : IM_COL32(210, 214, 222, 255),
                  8.0f);

    draw->AddText(ImVec2(min.x + kPad, min.y + kPad), kMutedText,
                  JoinTags(note).c_str());
    std::string edited = "Edited " + FormatAge(app.now - note.editedAt);
    draw->AddText(ImVec2(min.x + kPad, barTop - lineHeight - kPad), kMutedText,
                  edited.c_str());

    // Long titles are cut at the card edge
    ImGui::PushClipRect(ImVec2(min.x, barTop), ImVec2(max.x - 2 * kPad, max.y),
                        true);
    draw->AddText(
        ImVec2(min.x + kPad, barTop + (kNameBarHeight - lineHeight) / 2),
        IM_COL32_WHITE, note.title.c_str());
    ImGui::PopClipRect();
    ImGui::PopID();
}

// How many cards fit across the space left in the window
static int GridColumns() {
    float spacing = ImGui::GetStyle().ItemSpacing.x;
    return std::max(1, static_cast<int>(
                           (ImGui::GetContentRegionAvail().x + spacing) /
                           (kCardWidth + spacing)));
}

static void DrawNoteGrid(App& app,
                         const std::vector<const NoteSummary*>& notes) {
    int columns = GridColumns();
    for (size_t i = 0; i < notes.size(); i++) {
        if (i % columns != 0) {
            ImGui::SameLine();
        }
        DrawNoteCard(app, *notes[i]);
    }
}

static void DrawNoteList(App& app,
                         const std::vector<const NoteSummary*>& notes) {
    if (!ImGui::BeginTable("notes", 3,
                           ImGuiTableFlags_RowBg |
                               ImGuiTableFlags_BordersInnerH)) {
        return;
    }
    ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Tags");
    ImGui::TableSetupColumn("Edited");
    ImGui::TableHeadersRow();

    for (const NoteSummary* note : notes) {
        ImGui::PushID(note->id.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable(note->title.c_str(), false,
                              ImGuiSelectableFlags_SpanAllColumns)) {
            app.OpenNote(note->id);
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(JoinTags(*note).c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(FormatAge(app.now - note->editedAt).c_str());
        ImGui::PopID();
    }
    ImGui::EndTable();
}

static void DrawSidebar(App&) {
    ImGui::TextUnformatted("TrackNote");
    ImGui::Separator();
}

static void DrawToolbar(App& app) {
    LibraryUi& ui = app.libraryUi;

    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::InputTextWithHint("##search", "Search notes", ui.search,
                                 sizeof(ui.search))) {
        ui.query.search = ui.search;
    }

    ImGui::SameLine();
    if (ImGui::RadioButton("Grid", ui.grid)) {
        ui.grid = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("List", !ui.grid)) {
        ui.grid = false;
    }

    // Sort by date opened, date created, tag, or name
    static const char* kSortNames[] = {"Date edited", "Date opened",
                                       "Date created", "Name", "Tag"};
    int sortKey = static_cast<int>(ui.query.sortKey);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(140.0f);
    if (ImGui::Combo("##sort", &sortKey, kSortNames,
                     IM_ARRAYSIZE(kSortNames))) {
        ui.query.sortKey = static_cast<SortKey>(sortKey);
    }
    ImGui::SameLine();
    if (ImGui::Button(ui.query.reversed ? "Reversed" : "Default order")) {
        ui.query.reversed = !ui.query.reversed;
    }

    ImGui::SameLine();
    if (ImGui::Button("New Note")) {
        std::string id = app.library.CreateNote(ui.query.folderId, app.now);
        if (!id.empty()) {
            app.OpenNote(id);
        }
    }
}

void DrawLibraryScreen(App& app) {
    ImGui::BeginChild("sidebar", ImVec2(kSidebarWidth, 0),
                      ImGuiChildFlags_Borders);
    DrawSidebar(app);
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginGroup();
    DrawToolbar(app);

    std::vector<const NoteSummary*> notes =
        app.library.Query(app.libraryUi.query);
    ImGui::TextDisabled("%zu notes", notes.size());
    ImGui::Separator();

    ImGui::BeginChild("notes");
    if (notes.empty()) {
        ImGui::TextDisabled("No notes here yet");
    } else if (app.libraryUi.grid) {
        DrawNoteGrid(app, notes);
    } else {
        DrawNoteList(app, notes);
    }
    ImGui::EndChild();
    ImGui::EndGroup();
}
