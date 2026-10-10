#include "./App.hpp"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <functional>

static constexpr float kSidebarWidth = 210.0f;
static constexpr float kCardWidth = 220.0f;
static constexpr float kCardHeight = 140.0f;
static constexpr float kNameBarHeight = 34.0f;
static constexpr float kPad = 10.0f;

static const ImU32 kNameBarColor = IM_COL32(44, 52, 68, 255);
static const ImU32 kMutedText = IM_COL32(110, 116, 128, 255);
static const ImU32 kGold = IM_COL32(245, 185, 40, 255);
static constexpr float kStarRadius = 8.0f;
static constexpr float kPi = 3.14159265f;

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

// ImGui only fills convex shapes, so a filled star is a fan of triangles
static void DrawStar(ImDrawList* draw, ImVec2 center, float radius,
                     ImU32 color, bool filled) {
    ImVec2 points[10];
    for (int i = 0; i < 10; i++) {
        float angle = -kPi / 2 + i * kPi / 5;
        float r = i % 2 == 0 ? radius : radius * 0.45f;
        points[i] = ImVec2(center.x + std::cos(angle) * r,
                           center.y + std::sin(angle) * r);
    }
    for (int i = 0; filled && i < 10; i++) {
        draw->AddTriangleFilled(center, points[i], points[(i + 1) % 10],
                                color);
    }
    if (!filled) {
        draw->AddPolyline(points, 10, color, ImDrawFlags_Closed, 1.5f);
    }
}

// An empty star while hovering, a gold one once favorited.
// Returns true when clicked
static bool StarButton(ImVec2 center, bool favorite, bool show,
                       ImU32 emptyColor) {
    ImVec2 size(2 * kStarRadius + 4, 2 * kStarRadius + 4);
    ImGui::SetCursorScreenPos(
        ImVec2(center.x - size.x / 2, center.y - size.y / 2));
    bool clicked = ImGui::InvisibleButton("star", size);
    if (favorite || show || ImGui::IsItemHovered()) {
        DrawStar(ImGui::GetWindowDrawList(), center, kStarRadius,
                 favorite ? kGold : emptyColor, favorite);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(favorite ? "Remove from favorites"
                                   : "Add to favorites");
    }
    return clicked;
}

static std::string Initials(const std::string& name) {
    std::string out;
    for (size_t i = 0; i < name.size() && out.size() < 2; i++) {
        if (name[i] != ' ' && (i == 0 || name[i - 1] == ' ')) {
            out += name[i];
        }
    }
    return out;
}

// A colored circle with the owner's initials. The color comes
// from the owner id so each person keeps the same one
static void DrawAvatar(ImDrawList* draw, ImVec2 center, float radius,
                       const Person& owner) {
    static const ImU32 kColors[] = {
        IM_COL32(231, 111, 81, 255), IM_COL32(42, 157, 143, 255),
        IM_COL32(94, 96, 206, 255), IM_COL32(233, 150, 58, 255)};
    ImU32 color = kColors[std::hash<std::string>{}(owner.id) % 4];
    draw->AddCircleFilled(center, radius, color);

    std::string initials = Initials(owner.name);
    ImVec2 size = ImGui::CalcTextSize(initials.c_str());
    draw->AddText(ImVec2(center.x - size.x / 2, center.y - size.y / 2),
                  IM_COL32_WHITE, initials.c_str());
}

static void DrawNoteCard(App& app, const NoteSummary& note) {
    ImGui::PushID(note.id.c_str());
    ImVec2 min = ImGui::GetCursorScreenPos();
    ImVec2 max(min.x + kCardWidth, min.y + kCardHeight);
    ImGui::BeginGroup();
    ImGui::SetNextItemAllowOverlap(); // lets the star take its own clicks
    if (ImGui::InvisibleButton("card", ImVec2(kCardWidth, kCardHeight))) {
        app.OpenNote(note.id);
    }
    bool hovered = ImGui::IsMouseHoveringRect(min, max);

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
    if (app.library.IsShared(note)) {
        float radius = 12.0f;
        DrawAvatar(draw, ImVec2(max.x - kPad - radius, min.y + kPad + radius),
                   radius, note.owner);
        draw->AddText(ImVec2(min.x + kPad, min.y + kPad + lineHeight + 4),
                      kMutedText, ("Owner: " + note.owner.name).c_str());
    }

    std::string edited = "Edited " + FormatAge(app.now - note.editedAt);
    draw->AddText(ImVec2(min.x + kPad, barTop - lineHeight - kPad), kMutedText,
                  edited.c_str());

    // Long titles are cut before the star
    float starX = max.x - kPad - kStarRadius;
    ImGui::PushClipRect(ImVec2(min.x, barTop),
                        ImVec2(starX - kStarRadius - 4, max.y), true);
    draw->AddText(
        ImVec2(min.x + kPad, barTop + (kNameBarHeight - lineHeight) / 2),
        IM_COL32_WHITE, note.title.c_str());
    ImGui::PopClipRect();

    // White outline stands out against the dark name bar
    if (StarButton(ImVec2(starX, barTop + kNameBarHeight / 2), note.favorite,
                   hovered, IM_COL32_WHITE)) {
        app.library.ToggleFavorite(note.id);
    }
    ImGui::EndGroup();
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
    if (!ImGui::BeginTable("notes", 5,
                           ImGuiTableFlags_RowBg |
                               ImGuiTableFlags_BordersInnerH)) {
        return;
    }
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed,
                            2 * kStarRadius + 4);
    ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Tags");
    ImGui::TableSetupColumn("Edited");
    ImGui::TableSetupColumn("Owner");
    ImGui::TableHeadersRow();

    for (const NoteSummary* note : notes) {
        ImGui::PushID(note->id.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImVec2 cell = ImGui::GetCursorScreenPos();
        float rowHeight = ImGui::GetTextLineHeight();
        bool rowHovered = ImGui::IsMouseHoveringRect(
            ImVec2(cell.x, cell.y),
            ImVec2(cell.x + ImGui::GetWindowWidth(), cell.y + rowHeight));
        if (StarButton(ImVec2(cell.x + kStarRadius + 2, cell.y + rowHeight / 2),
                       note->favorite, rowHovered, kMutedText)) {
            app.library.ToggleFavorite(note->id);
        }

        ImGui::TableNextColumn();
        if (ImGui::Selectable(note->title.c_str(), false,
                              ImGuiSelectableFlags_SpanAllColumns |
                                  ImGuiSelectableFlags_AllowOverlap)) {
            app.OpenNote(note->id);
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(JoinTags(*note).c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(FormatAge(app.now - note->editedAt).c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(
            app.library.IsShared(*note) ? note->owner.name.c_str() : "Me");
        ImGui::PopID();
    }
    ImGui::EndTable();
}

static void DrawFolderTree(App& app, const std::string& parentId) {
    LibraryQuery& query = app.libraryUi.query;
    for (const Folder* folder : app.library.ChildFolders(parentId)) {
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                                   ImGuiTreeNodeFlags_SpanAvailWidth;
        if (app.library.ChildFolders(folder->id).empty()) {
            flags |= ImGuiTreeNodeFlags_Leaf;
        }
        if (folder->id == query.folderId) {
            flags |= ImGuiTreeNodeFlags_Selected;
        }

        bool open = ImGui::TreeNodeEx(folder->id.c_str(), flags, "%s",
                                      folder->name.c_str());
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
            query.folderId = folder->id;
            query.view = LibraryView::All;
        }
        if (open) {
            DrawFolderTree(app, folder->id);
            ImGui::TreePop();
        }
    }
}

static void DrawSidebar(App& app) {
    LibraryQuery& query = app.libraryUi.query;
    ImGui::TextUnformatted("TrackNote");
    ImGui::Separator();

    // Quick filters across the whole library
    ImGui::TextDisabled("Views");
    if (ImGui::Selectable("All notes", query.view == LibraryView::All)) {
        query.view = LibraryView::All;
        query.folderId.clear();
    }
    if (ImGui::Selectable("    Favorites",
                          query.view == LibraryView::Favorites)) {
        query.view = LibraryView::Favorites;
        query.folderId.clear();
    }
    ImVec2 itemMin = ImGui::GetItemRectMin();
    DrawStar(ImGui::GetWindowDrawList(),
             ImVec2(itemMin.x + kStarRadius,
                    itemMin.y + ImGui::GetItemRectSize().y / 2),
             kStarRadius - 1, kGold, true);
    if (ImGui::Selectable("Recently edited",
                          query.view == LibraryView::Recent)) {
        query.view = LibraryView::Recent;
        query.folderId.clear();
        query.sortKey = SortKey::Edited;
        query.reversed = false;
    }
    if (ImGui::Selectable("Shared with me",
                          query.view == LibraryView::Shared)) {
        query.view = LibraryView::Shared;
        query.folderId.clear();
    }
    ImGui::Separator();

    ImGui::TextDisabled("Folders");
    if (ImGui::Selectable("Library", query.view == LibraryView::All &&
                                         query.folderId.empty())) {
        query.folderId.clear();
    }
    DrawFolderTree(app, "");

    // The user chooses where to look for notes
    ImGui::Separator();
    ImGui::TextDisabled("Notes folder");
    LibraryUi& ui = app.libraryUi;
    ImGui::SetNextItemWidth(-1.0f);
    bool enter = ImGui::InputTextWithHint(
        "##folder", "/path/to/notes", ui.notesFolder, sizeof(ui.notesFolder),
        ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::Button("Open") || enter) {
        app.UseNotesFolder(ui.notesFolder);
    }
    ImGui::SameLine();
    if (ImGui::Button("Sample notes")) {
        app.UseSampleNotes();
    }
    if (!ui.notesFolderError.empty()) {
        ImGui::PushTextWrapPos();
        ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "%s",
                           ui.notesFolderError.c_str());
        ImGui::PopTextWrapPos();
    }
}

// The path to the open folder, each part clickable
static void DrawBreadcrumbs(App& app) {
    LibraryQuery& query = app.libraryUi.query;
    if (ImGui::SmallButton("Library")) {
        query.folderId.clear();
    }
    for (const Folder* folder : app.library.FolderPath(query.folderId)) {
        ImGui::SameLine();
        ImGui::TextDisabled(">");
        ImGui::SameLine();
        ImGui::PushID(folder->id.c_str());
        if (ImGui::SmallButton(folder->name.c_str())) {
            query.folderId = folder->id;
        }
        ImGui::PopID();
    }
}

static void DrawSubfolders(App& app) {
    LibraryQuery& query = app.libraryUi.query;
    std::vector<const Folder*> folders =
        app.library.ChildFolders(query.folderId);
    int columns = GridColumns();
    for (size_t i = 0; i < folders.size(); i++) {
        if (i % columns != 0) {
            ImGui::SameLine();
        }
        std::string label = "[ ] " + folders[i]->name + "  (" +
                            std::to_string(app.library.CountNotes(
                                folders[i]->id)) +
                            ")##" + folders[i]->id;
        if (ImGui::Button(label.c_str(), ImVec2(kCardWidth, 0))) {
            query.folderId = folders[i]->id;
        }
    }
    if (!folders.empty()) {
        ImGui::Spacing();
    }
}

static void DrawNewFolderPopup(App& app) {
    LibraryUi& ui = app.libraryUi;
    if (!ImGui::BeginPopup("new-folder")) {
        return;
    }
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    bool enter = ImGui::InputTextWithHint("##name", "Folder name",
                                          ui.newFolderName,
                                          sizeof(ui.newFolderName),
                                          ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::Button("Create") || enter) {
        std::string id =
            app.library.CreateFolder(ui.newFolderName, ui.query.folderId);
        ui.newFolderError = id.empty();
        if (!id.empty()) {
            ui.query.folderId = id;
            ui.newFolderName[0] = '\0';
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        ImGui::CloseCurrentPopup();
    }
    if (ui.newFolderError) {
        ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f),
                           "Name is empty or already used here");
    }
    ImGui::EndPopup();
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
    if (ImGui::Button("New Folder")) {
        ui.newFolderError = false;
        ImGui::OpenPopup("new-folder");
    }
    DrawNewFolderPopup(app);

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
    DrawBreadcrumbs(app);
    DrawToolbar(app);

    app.libraryUi.query.now = app.now;
    std::vector<const NoteSummary*> notes =
        app.library.Query(app.libraryUi.query);
    ImGui::TextDisabled("%zu notes", notes.size());
    ImGui::Separator();

    ImGui::BeginChild("notes");
    if (app.libraryUi.query.search.empty() &&
        app.libraryUi.query.view == LibraryView::All) {
        DrawSubfolders(app);
    }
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
