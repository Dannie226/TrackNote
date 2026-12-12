#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include "account/Account.hpp"
#include "account/CloudNotes.hpp"
#include "account/SharedNotes.hpp"
#include "file/NoteFile.hpp"
#include "model/DiskNoteSource.hpp"
#include <cstdio>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

// One row like the other screens, or two when the window is too narrow
static constexpr float kHeaderHeight = 88.0f;
static constexpr float kTallHeaderHeight = 116.0f;
static constexpr float kBarHeight = 50.0f;
static constexpr float kPad = 32.0f;
static constexpr float kCardHeight = 210.0f;
static constexpr float kRowHeight = 56.0f;

static const char* SortLabel(SortKey key) {
    switch (key) {
    case SortKey::Edited:
        return "Date Edited";
    case SortKey::Opened:
        return "Date Opened";
    case SortKey::Created:
        return "Date Created";
    case SortKey::Name:
        return "Name";
    case SortKey::Tag:
        return "Tag";
    }
    return "";
}

static bool UsingDisk(const App& app) {
    return app.libraryUi.notesFolder[0] != '\0';
}

// Where notes come from: a folder on disk or the built-in samples
static void DrawNotesFolderPopup(App& app) {
    LibraryUi& ui = app.libraryUi;
    ImGui::SetNextWindowSize(ImVec2(380, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
    if (ImGui::BeginPopup("##notes-folder")) {
        ImGui::PushFont(app.fonts.medium, app.fonts.medium->LegacySize);
        ImGui::TextUnformatted("Notes folder");
        ImGui::PopFont();
        ImGui::TextDisabled("TrackNote looks for .trkn notes in this folder");
        ImGui::SetNextItemWidth(-1);
        bool enter = ImGui::InputTextWithHint(
            "##folder", "/path/to/notes", ui.notesFolder,
            sizeof(ui.notesFolder), ImGuiInputTextFlags_EnterReturnsTrue);
        if (ui::Button("##open", app.fonts, Icon::Folder, "Open", true, 32) ||
            enter) {
            if (app.UseNotesFolder(ui.notesFolder)) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();

        if (!ui.notesFolderError.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, Palette::Error);
            ImGui::TextWrapped("%s", ui.notesFolderError.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

static std::string CopyDestination(const CopyUi& ui, const std::string& title) {
    return (ui.folder.empty() ? "" : ui.folder + "/") + title + ".trkn";
}

static bool CopyNameTaken(App& app, const std::string& file) {
    return app.library.FindNote(file) || app.library.IsInCloud(file);
}

static void AskToCopy(App& app, const NoteSummary* note, CopyUi::Kind kind) {
    CopyUi& ui = app.libraryUi.copying;
    if (ui.task.valid())
        return;
    ui.kind = kind;
    ui.destination =
        kind == CopyUi::Kind::Local ||
                (note && UsingDisk(app) && !app.library.IsOnServer(note->id))
            ? CopyUi::Destination::Local
            : CopyUi::Destination::Cloud;
    ui.sourceId = note ? note->id : "";
    ui.file =
        note ? (kind == CopyUi::Kind::Shared  ? SharedNoteFile(*note)
                : kind == CopyUi::Kind::Owned ? app.library.CloudFile(note->id)
                                              : note->id)
             : "";
    ui.folder.clear();
    if (kind == CopyUi::Kind::Local || kind == CopyUi::Kind::Owned) {
        auto slash = ui.file.rfind('/');
        if (slash != std::string::npos)
            ui.folder = ui.file.substr(0, slash);
    }
    std::string base = "Copy of " + (note ? note->title : "Public note");
    std::string title = base;
    for (int n = 2; CopyNameTaken(app, CopyDestination(ui, title)); ++n)
        title = base + " " + std::to_string(n);
    std::snprintf(ui.name, sizeof(ui.name), "%s", title.c_str());
    ui.publicLink[0] = 0;
    ui.error.clear();
    ui.notice.clear();
    ui.cloudNotice = false;
    ui.session = app.sessionGeneration;
    ui.open = true;
}

static void ShowCopyDestination(App& app, bool cloud,
                                const std::string& folder) {
    auto& ui = app.libraryUi;
    ui.query.view = cloud ? LibraryView::Cloud : LibraryView::All;
    ui.query.folderId = cloud ? "" : folder;
    ui.query.search.clear();
    ui.query.tag.clear();
    ui.search[0] = 0;
}

static void DrawCopyDialog(App& app) {
    CopyUi& ui = app.libraryUi.copying;
    if (ui.task.valid() && ui.task.wait_for(std::chrono::seconds(0)) ==
                               std::future_status::ready) {
        auto result = ui.task.get();
        if (ui.session == app.sessionGeneration) {
            ui.error = std::move(result.error);
            if (ui.error.empty() && !result.localFile.empty() &&
                app.library.AddLocalNoteFile(result.localFile, result.bytes)
                    .empty()) {
                ui.error = "Couldn't save the copy in the notes folder.";
            }
            if (result.cloudCreated || ui.error.empty()) {
                ui.open = false;
                ui.cloudNotice = result.cloudCreated;
                app.libraryUi.refreshShared |= result.cloudCreated;
                if (!ui.error.empty()) {
                    ui.notice = "Copy created in My Cloud. " + ui.error;
                } else if (!result.cloudCreated) {
                    ui.notice = "Copy created on this computer.";
                } else if (result.localFile.empty()) {
                    ui.notice = "Copy created in My Cloud.";
                } else {
                    ui.notice =
                        "Copy created on this computer and in My Cloud.";
                }
                ShowCopyDestination(app, result.cloudCreated, ui.folder);
            }
        }
    }
    if (ui.open && !ImGui::IsPopupOpen("Copy note"))
        ImGui::OpenPopup("Copy note");
    ImGui::SetNextWindowSize(ImVec2(460, 0));
    if (!ImGui::BeginPopupModal("Copy note", nullptr,
                                ImGuiWindowFlags_NoResize))
        return;
    if (!ui.open || ui.session != app.sessionGeneration) {
        ui.open = false;
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    bool busy = ui.task.valid();
    ImGui::BeginDisabled(busy);
    const bool publicLink = ui.kind == CopyUi::Kind::Public;
    const bool cloudSource = ui.kind != CopyUi::Kind::Local;
    const bool canCopyLocal = UsingDisk(app) && !publicLink;
    const bool canCopyCloud = cloudSource && app.server.Ready();
    if (canCopyLocal && canCopyCloud) {
        ImGui::TextUnformatted("Copy destination");
        if (ImGui::RadioButton("This computer",
                               ui.destination == CopyUi::Destination::Local)) {
            ui.destination = CopyUi::Destination::Local;
            ui.error.clear();
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("My Cloud",
                               ui.destination == CopyUi::Destination::Cloud)) {
            ui.destination = CopyUi::Destination::Cloud;
            ui.error.clear();
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("Both",
                               ui.destination == CopyUi::Destination::Both)) {
            ui.destination = CopyUi::Destination::Both;
            ui.error.clear();
        }
    }
    const bool local = ui.destination != CopyUi::Destination::Cloud;
    const bool cloud = ui.destination != CopyUi::Destination::Local;
    const NoteSummary* source = app.library.FindNote(ui.sourceId);
    const bool fromDisk =
        local && !cloud && !app.library.IsOnServer(ui.sourceId);
    if (!ui.file.empty())
        ImGui::TextWrapped("Source: %s (%s)", ui.file.c_str(),
                           fromDisk ? "saved on this computer"
                                    : "saved in the cloud");
    ImGui::TextWrapped("Destination: %s / %s",
                       local && cloud ? "This computer and My Cloud"
                       : local        ? "This computer"
                                      : "My Cloud",
                       ui.folder.empty() ? "Library" : ui.folder.c_str());
    if (cloudSource && !publicLink && !canCopyLocal)
        ImGui::TextDisabled("Set a notes folder to copy to this computer.");
    if (ui.kind == CopyUi::Kind::Public) {
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##public-source", "Public note link or ID",
                                 ui.publicLink, sizeof(ui.publicLink));
    }
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##copy-name", ui.name, sizeof(ui.name));
    ImGui::TextDisabled("Note name (.trkn is added automatically)");
    bool copy = ImGui::Button("Copy");
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ui.open = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    if (copy) {
        std::string title = ui.name;
        auto first = title.find_first_not_of(' ');
        title =
            first == std::string::npos
                ? ""
                : title.substr(first, title.find_last_not_of(' ') - first + 1);
        std::string destination = CopyDestination(ui, title);
        std::string publicId = ParsePublicNoteId(ui.publicLink);
        ui.error.clear();
        if (title.empty() || title.find('/') != std::string::npos ||
            !DiskNoteSource::IsSafeNoteId(destination))
            ui.error = "Enter a valid note name without path separators.";
        else if (CopyNameTaken(app, destination))
            ui.error = "That name is already in use on this computer or in "
                       "My Cloud. Choose another name for the copy.";
        else if (!publicLink && !source)
            ui.error = "The source note is no longer in your library.";
        else if (local && !canCopyLocal)
            ui.error = "Set a notes folder to copy to this computer.";
        else if (!fromDisk && !app.server.Ready())
            ui.error = "Sign in to copy notes from the cloud.";
        else if (ui.kind == CopyUi::Kind::Public && publicId.empty())
            ui.error = "Enter a public note ID or TrackNote public link.";
        else if (fromDisk) {
            if (app.library.CopyLocalNote(ui.sourceId, destination, app.now)
                    .empty())
                ui.error = "Couldn't copy the saved note. Check the name and "
                           "folder permissions.";
            else {
                ShowCopyDestination(app, false, ui.folder);
                ui.notice = "Copy created on this computer.";
                ui.open = false;
                ImGui::CloseCurrentPopup();
            }
        } else {
            ui.task = std::async(
                std::launch::async,
                [server = app.server, kind = ui.kind, file = ui.file,
                 note = source ? *source : NoteSummary{}, publicId, destination,
                 local, cloud] {
                    CopyUi::Result result;
                    if (cloud) {
                        if (kind == CopyUi::Kind::Public)
                            result.error =
                                CopyPublicNote(server, publicId, destination);
                        else if (kind == CopyUi::Kind::Shared)
                            result.error = CopySharedNote(
                                server, file, note.owner.id, destination);
                        else
                            result.error =
                                CopyOwnedNote(server, file, destination);
                        if (!result.error.empty())
                            return result;
                        result.cloudCreated = true;
                    }
                    if (local) {
                        result.localFile = destination;
                        if (cloud) {
                            result.error =
                                FetchOwnNote(server, destination, result.bytes);
                            if (!result.error.empty()) {
                                result.error =
                                    "Couldn't download the local copy: " +
                                    result.error;
                            }
                        } else if (kind == CopyUi::Kind::Shared) {
                            result.error =
                                FetchSharedNote(server, note, result.bytes);
                        } else {
                            result.error =
                                FetchOwnNote(server, file, result.bytes);
                        }
                    }
                    return result;
                });
        }
    }
    if (busy)
        ImGui::TextUnformatted("Copying...");
    if (!ui.error.empty())
        ImGui::TextWrapped("%s", ui.error.c_str());
    ImGui::EndPopup();
}

// Returns the header's height
static float DrawHeader(App& app, ImVec2 origin, float width) {
    LibraryUi& ui = app.libraryUi;
    ImDrawList* draw = ImGui::GetWindowDrawList();

    std::string greeting = "Welcome back, " + FirstName(app.UserName());
    std::string where = UsingDisk(app)
                            ? std::string(" notes in ") + ui.notesFolder
                            : " sample notes";
    std::string summary =
        "You have " + std::to_string(app.library.CountNotes("")) + where;

    float folderWidth = ui::Measure(app.fonts.medium, "Notes Folder").x + 64;
    float publicWidth =
        ui::Measure(app.fonts.medium, "Copy public note...").x + 24;
    float newWidth = ui::Measure(app.fonts.medium, "New Note").x + 64;
    float searchWidth = std::min(260.0f, std::max(140.0f, width * 0.22f));
    float actions = folderWidth + publicWidth + newWidth + searchWidth + 36;
    // The buttons go beside the greeting when it fits, and a long folder
    // path in the summary is cut short to make room
    float room = width - 2 * kPad - 24 - actions;
    bool oneRow =
        room >=
        std::max(160.0f, ui::Measure(app.fonts.heading, greeting.c_str()).x);
    summary =
        ui::Ellipsize(app.fonts.body, summary, oneRow ? room : width * 0.4f);
    float height = oneRow ? kHeaderHeight : kTallHeaderHeight;
    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height),
                        Palette::HeaderBg);
    float textY = origin.y + (oneRow ? 24 : 14);
    ui::DrawText(draw, app.fonts.heading, ImVec2(origin.x + kPad, textY),
                 Palette::Text, greeting.c_str());
    ui::DrawText(draw, app.fonts.body, ImVec2(origin.x + kPad, textY + 28),
                 Palette::TextMuted, summary.c_str());

    // Laid out from the right edge
    float right = origin.x + width - kPad;
    float y = origin.y + (oneRow ? 25 : 65);

    ImGui::SetCursorScreenPos(ImVec2(right - folderWidth, y));
    if (ui::Button("##notes-folder-button", app.fonts, Icon::HardDrive,
                   "Notes Folder", false)) {
        ui.notesFolderError.clear();
        ImGui::OpenPopup("##notes-folder");
    }
    DrawNotesFolderPopup(app);

    right -= folderWidth + 12;
    ImGui::SetCursorScreenPos(ImVec2(right - publicWidth, y));
    ImGui::BeginDisabled(!app.server.Ready() || ui.copying.task.valid());
    if (ImGui::Button("Copy public note...", ImVec2(publicWidth, 38)))
        AskToCopy(app, nullptr, CopyUi::Kind::Public);
    ImGui::EndDisabled();
    // Says why it's grayed out, since a disabled button gets no tooltip
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled |
                             ImGuiHoveredFlags_DelayNormal)) {
        ImGui::SetTooltip("%s", !app.server.Ready()
                                    ? "Log in to copy a public note from its "
                                      "link or ID"
                                : ui.copying.task.valid()
                                    ? "Copying a note..."
                                    : "Copy a public note into your library "
                                      "from its link or ID");
    }
    right -= publicWidth + 12;
    ImGui::SetCursorScreenPos(ImVec2(right - newWidth, y));
    if (ui::Button("##new-note", app.fonts, Icon::FilePlus, "New Note", true)) {
        OpenTemplatePicker(app);
    }
    DrawTemplatePicker(app);

    right -= newWidth + 12;
    ImGui::SetCursorScreenPos(ImVec2(right - searchWidth, y + 1));
    if (ui::SearchBox("##search", app.fonts, ui.search, sizeof(ui.search),
                      searchWidth, "Search notes, tags...")) {
        ui.query.search = ui.search;
    }
    return height;
}

// Views first, then a chip per tag, then sort and layout on the right
// Returns its height, taller while it shows a scrollbar
static float DrawFilterBar(App& app, ImVec2 origin, float width) {
    LibraryUi& ui = app.libraryUi;
    LibraryQuery& query = ui.query;

    struct ViewChip {
        const char* label;
        LibraryView view;
    };
    const ViewChip views[] = {{"All Notes", LibraryView::All},
                              {"Favorites", LibraryView::Favorites},
                              {"Recently Edited", LibraryView::Recent},
                              {"Shared with Me", LibraryView::Shared},
                              {"My Cloud", LibraryView::Cloud}};
    std::string sortText =
        std::string(SortLabel(query.sortKey)) + "  " + Icon::ChevronDown;
    float sortWidth = ui::Measure(app.fonts.medium, sortText.c_str()).x;

    // The views and the sort and layout controls always show whole. A
    // window too narrow for them scrolls the bar instead of overlapping
    float viewsWidth = kPad;
    for (const ViewChip& chip : views) {
        bool star = chip.view == LibraryView::Favorites;
        viewsWidth += ui::Measure(app.fonts.body, chip.label).x + 20 +
                      (star ? 16 : 0) + 8;
    }
    float controlsWidth = sortWidth + 178 + kPad; // from the order button
    float inner = std::max(width, viewsWidth + 16 + controlsWidth);
    float height =
        kBarHeight + (inner > width ? ImGui::GetStyle().ScrollbarSize : 0);
    ImGui::SetCursorScreenPos(origin);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::BarBg);
    ImGui::SetNextWindowContentSize(ImVec2(inner, kBarHeight));
    ImGui::BeginChild("##filter-bar", ImVec2(width, height), 0,
                      ImGuiWindowFlags_HorizontalScrollbar);
    origin = ImGui::GetCursorScreenPos();
    width = inner;
    ImDrawList* draw = ImGui::GetWindowDrawList();

    ImGui::SetCursorScreenPos(ImVec2(origin.x + kPad, origin.y + 12));
    for (const ViewChip& chip : views) {
        bool selected = query.view == chip.view && query.tag.empty();
        ImGui::PushID(chip.label);
        if (ui::Chip("##view", app.fonts.body, chip.label, selected,
                     chip.view == LibraryView::Favorites)) {
            query.view = chip.view;
            app.libraryUi.refreshShared |= chip.view == LibraryView::Shared ||
                                           chip.view == LibraryView::Cloud;
            query.tag.clear();
            query.folderId.clear();
            if (chip.view == LibraryView::Recent) {
                query.sortKey = SortKey::Edited;
                query.reversed = false;
            }
        }
        ImGui::PopID();
        ImGui::SameLine(0, 8);
    }

    // Tags stop before the sort controls instead of overlapping them
    float tagLimit = origin.x + width - controlsWidth - 16;
    for (const std::string& tag : app.library.AllTags()) {
        float chipWidth = ui::Measure(app.fonts.body, tag.c_str()).x + 20;
        if (ImGui::GetCursorScreenPos().x + chipWidth > tagLimit) {
            break;
        }
        ImGui::PushID(tag.c_str());
        if (ui::Chip("##tag", app.fonts.body, tag.c_str(), query.tag == tag)) {
            query.tag = query.tag == tag ? "" : tag;
            query.view = LibraryView::All;
        }
        ImGui::PopID();
        ImGui::SameLine(0, 8);
    }

    float right = origin.x + width - kPad;
    ImGui::SetCursorScreenPos(ImVec2(right - 64, origin.y + 11));
    if (ui::IconButton("##grid", app.fonts.body, Icon::LayoutGrid,
                       ImVec2(28, 28), ui.grid, "Grid")) {
        ui.grid = true;
    }
    ImGui::SameLine(0, 4);
    if (ui::IconButton("##list", app.fonts.body, Icon::List, ImVec2(28, 28),
                       !ui.grid, "List")) {
        ui.grid = false;
    }

    // Sort by date opened, date created, tag, or name
    float sortX = right - 84 - sortWidth;
    ui::DrawText(draw, app.fonts.body, ImVec2(sortX - 56, origin.y + 17),
                 Palette::TextMuted, "Sort by:");
    ImGui::SetCursorScreenPos(ImVec2(sortX, origin.y + 11));
    if (ImGui::InvisibleButton("##sort", ImVec2(sortWidth, 28))) {
        ImGui::OpenPopup("##sort-menu");
    }
    ui::DrawText(draw, app.fonts.medium, ImVec2(sortX, origin.y + 17),
                 Palette::Text, sortText.c_str());

    ImGui::SetCursorScreenPos(ImVec2(sortX - 56 - 38, origin.y + 11));
    if (ui::IconButton("##direction", app.fonts.body,
                       query.reversed ? Icon::SortAsc : Icon::SortDesc,
                       ImVec2(28, 28), false,
                       query.reversed ? "Reversed order" : "Default order")) {
        query.reversed = !query.reversed;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6, 6));
    if (ImGui::BeginPopup("##sort-menu")) {
        for (SortKey key : {SortKey::Edited, SortKey::Opened, SortKey::Created,
                            SortKey::Name, SortKey::Tag}) {
            if (ImGui::Selectable(SortLabel(key), query.sortKey == key, 0,
                                  ImVec2(160, 0))) {
                query.sortKey = key;
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    return height;
}

// The path to the open folder. Click any part to go back up
static void DrawBreadcrumbs(App& app) {
    LibraryQuery& query = app.libraryUi.query;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    std::vector<const Folder*> path = app.library.FolderPath(query.folderId);

    auto crumb = [&](const std::string& label, bool last,
                     const std::string& folderId) {
        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImVec2 size = ui::Measure(app.fonts.medium, label.c_str());
        if (ImGui::InvisibleButton("##crumb", ImVec2(size.x, 24)) && !last) {
            query.folderId = folderId;
        }
        bool hovered = ImGui::IsItemHovered() && !last;
        ui::DrawText(draw, app.fonts.medium, ImVec2(pos.x, pos.y + 4),
                     last      ? Palette::Text
                     : hovered ? Palette::Accent
                               : Palette::TextMuted,
                     label.c_str());
        if (!last) {
            ImGui::SameLine(0, 6);
            ui::DrawText(draw, app.fonts.body,
                         ImVec2(ImGui::GetCursorScreenPos().x, pos.y + 4),
                         Palette::TextFaint, Icon::ChevronRight);
            ImGui::SameLine(0, 22);
        }
    };

    ImGui::PushID("root");
    crumb(std::string(Icon::Home) + "  My Library", path.empty(), "");
    ImGui::PopID();
    for (size_t i = 0; i < path.size(); i++) {
        ImGui::PushID(static_cast<int>(i));
        crumb(path[i]->name, i + 1 == path.size(), path[i]->id);
        ImGui::PopID();
    }
}

static void DrawNewFolderPopup(App& app) {
    LibraryUi& ui = app.libraryUi;
    ImGui::SetNextWindowSize(ImVec2(320, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
    if (ImGui::BeginPopupModal("New Folder", nullptr,
                               ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoTitleBar)) {
        ImGui::PushFont(app.fonts.medium, app.fonts.medium->LegacySize);
        ImGui::TextUnformatted("New folder");
        ImGui::PopFont();
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1);
        bool enter = ImGui::InputTextWithHint(
            "##name", "Folder name", ui.newFolderName, sizeof(ui.newFolderName),
            ImGuiInputTextFlags_EnterReturnsTrue);
        if (ui.newFolderError) {
            ImGui::PushStyleColor(ImGuiCol_Text, Palette::Error);
            ImGui::TextUnformatted("Name is empty or already used here");
            ImGui::PopStyleColor();
        }

        if (ui::Button("##create", app.fonts, Icon::Check, "Create", true,
                       34) ||
            enter) {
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
        if (ui::Button("##cancel", app.fonts, "", "Cancel", false, 34) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

// Subfolders of the open folder, then a tile to make a new one
static void DrawFolders(App& app, float width) {
    LibraryUi& ui = app.libraryUi;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    constexpr float kTileWidth = 190.0f;
    constexpr float kTileHeight = 52.0f;
    float x0 = ImGui::GetCursorScreenPos().x;
    float x = x0;
    float y = ImGui::GetCursorScreenPos().y;
    auto nextTile = [&]() {
        if (x + kTileWidth > x0 + width) {
            x = x0;
            y += kTileHeight + 12;
        }
        ImGui::SetCursorScreenPos(ImVec2(x, y));
    };

    for (const Folder* folder : app.library.ChildFolders(ui.query.folderId)) {
        nextTile();
        ImGui::PushID(folder->id.c_str());
        if (ImGui::InvisibleButton("##folder",
                                   ImVec2(kTileWidth, kTileHeight))) {
            ui.query.folderId = folder->id;
        }
        bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();

        ImVec2 end(x + kTileWidth, y + kTileHeight);
        draw->AddRectFilled(ImVec2(x, y), end, Palette::CardBg, 10);
        draw->AddRect(ImVec2(x, y), end,
                      hovered ? Palette::Accent : Palette::CardBorder, 10);
        ui::DrawText(draw, app.fonts.icon, ImVec2(x + 14, y + 16),
                     Palette::Accent, Icon::Folder);
        std::string name =
            ui::Ellipsize(app.fonts.medium, folder->name, kTileWidth - 60);
        ui::DrawText(draw, app.fonts.medium, ImVec2(x + 44, y + 9),
                     Palette::Text, name.c_str());
        int notes = app.library.CountNotes(folder->id);
        std::string count =
            std::to_string(notes) + (notes == 1 ? " note" : " notes");
        ui::DrawText(draw, app.fonts.small, ImVec2(x + 44, y + 28),
                     Palette::TextMuted, count.c_str());
        x += kTileWidth + 12;
    }

    nextTile();
    if (ImGui::InvisibleButton("##new-folder",
                               ImVec2(kTileWidth, kTileHeight))) {
        ui.newFolderName[0] = '\0';
        ui.newFolderError = false;
        ImGui::OpenPopup("New Folder");
    }
    bool hovered = ImGui::IsItemHovered();
    ImU32 color = hovered ? Palette::Accent : Palette::TextMuted;
    draw->AddRect(ImVec2(x, y), ImVec2(x + kTileWidth, y + kTileHeight),
                  hovered ? Palette::Accent : Palette::ChipBorder, 10, 0, 1.5f);
    ui::DrawText(draw, app.fonts.icon, ImVec2(x + 14, y + 16), color,
                 Icon::FolderPlus);
    ui::DrawText(draw, app.fonts.medium, ImVec2(x + 44, y + 17), color,
                 "New Folder");
    DrawNewFolderPopup(app);

    ImGui::SetCursorScreenPos(ImVec2(x0, y + kTileHeight + 24));
}

// The handwriting preview waits on text recognition, so the box only
// keeps the mockup's shape for now
static void DrawPreview(App& app, ImDrawList* draw, ImVec2 pos, ImVec2 size) {
    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                        Palette::PreviewBg, 6);
    ui::DrawText(draw, app.fonts.small, ImVec2(pos.x + 10, pos.y + 12),
                 Palette::TextFaint, "No preview yet");
    float lineY = pos.y + 36;
    draw->AddLine(ImVec2(pos.x + 10, lineY), ImVec2(pos.x + 50, lineY),
                  Palette::Accent, 2);
    draw->AddLine(ImVec2(pos.x + 54, lineY), ImVec2(pos.x + 74, lineY),
                  Palette::Star, 2);
}

static void DrawTags(App& app, ImDrawList* draw, ImVec2 pos, float maxX,
                     const NoteSummary& note) {
    for (const std::string& tag : note.tags) {
        float width = ui::Measure(app.fonts.small, tag.c_str()).x + 12;
        if (pos.x + width > maxX) {
            break;
        }
        ImVec2 end(pos.x + width, pos.y + 18);
        draw->AddRectFilled(pos, end, Palette::ChipBg, 4);
        draw->AddRect(pos, end, Palette::CardBorder, 4);
        ui::DrawText(draw, app.fonts.small, ImVec2(pos.x + 6, pos.y + 2),
                     Palette::TextMuted, tag.c_str());
        pos.x += width + 6;
    }
}

// The edit date, and for shared notes the owner's avatar and name.
// Returns where the text starts so tags can stop before it
static float DrawFooterRight(App& app, ImDrawList* draw, ImVec2 right,
                             const NoteSummary& note) {
    std::string date = ui::RelativeDate(note.editedAt, app.now);
    float x = right.x - ui::Measure(app.fonts.small, date.c_str()).x;
    ui::DrawText(draw, app.fonts.small, ImVec2(x, right.y), Palette::TextMuted,
                 date.c_str());
    if (!app.library.IsShared(note)) {
        return x;
    }

    std::string owner = note.owner.name + "  ·";
    x -= ui::Measure(app.fonts.small, owner.c_str()).x + 6;
    ui::DrawText(draw, app.fonts.small, ImVec2(x, right.y), Palette::Text,
                 owner.c_str());
    x -= 14;
    ui::Avatar(draw, app.fonts.badge, ImVec2(x, right.y + 8), 9, note.owner.id,
               note.owner.name);
    return x - 12;
}

// Hidden until the card is hovered unless the note is a favorite. The
// empty star is amber so it stands out on the white title area
static void DrawFavoriteStar(App& app, ImVec2 center, bool cardHovered,
                             const NoteSummary& note) {
    ImGui::SetCursorScreenPos(ImVec2(center.x - 12, center.y - 12));
    bool clicked = ImGui::InvisibleButton("##star", ImVec2(24, 24));
    bool hovered = ImGui::IsItemHovered();
    if (clicked) {
        app.library.ToggleFavorite(note.id);
    }
    if (note.favorite || cardHovered || hovered) {
        ui::Star(ImGui::GetWindowDrawList(), center, 8, note.favorite,
                 hovered && !note.favorite ? Palette::Accent : Palette::Star);
    }
    ui::Tooltip(note.favorite ? "Remove from favorites" : "Add to favorites");
}

static void DrawBadge(App& app, ImDrawList* draw, ImVec2 pos,
                      const NoteSummary& note) {
    bool disk = UsingDisk(app);
    bool cloudOnly = app.library.IsCloudOnly(note.id);
    float x = pos.x;
    if (!cloudOnly) {
        x += ui::Badge(draw, app.fonts.badge, pos, disk ? "LOCAL" : "SAMPLE",
                       disk ? Palette::LocalBadge : Palette::CloudBadge,
                       disk ? Palette::LocalBadgeText : Palette::White) +
             6;
    }
    // Also in the cloud, or only there
    if (app.library.IsInCloud(note.id)) {
        x += ui::Badge(draw, app.fonts.badge, ImVec2(x, pos.y), "CLOUD",
                       Palette::CloudBadge, Palette::White) +
             6;
    }
    const Folder* folder = app.library.FindFolder(note.folderId);
    ui::DrawText(draw, app.fonts.small, ImVec2(x + 2, pos.y + 1),
                 Palette::TextFaint, folder ? folder->name.c_str() : "Library");
}

// Asks before deleting, in the dialog DrawDeleteDialog shows
static void AskToDelete(App& app, const NoteSummary& note, bool fromCloud) {
    app.libraryUi.deleteNoteId = note.id;
    app.libraryUi.deleteFromCloud = fromCloud;
    app.libraryUi.openDeleteDialog = true;
}

struct MoveUi {

    bool askToOpen = false;
    std::string noteId;
    std::string folder;
    std::string error;
};

static MoveUi gMove;
static std::string gMoveNotice;

static void AskToMove(const NoteSummary& note) {

    gMove.noteId = note.id;
    gMove.folder = note.folderId;
    gMove.error.clear();
    gMove.askToOpen = true;
}

static void ListFolders(App& app, const std::string& parent, int depth,
                        std::vector<std::pair<const Folder*, int>>& out) {

    if (depth > 16) {

        return;
    }

    for (const Folder* folder : app.library.ChildFolders(parent)) {

        out.push_back({folder, depth});
        ListFolders(app, folder->id, depth + 1, out);
    }
}

static std::string MoveNote(App& app, const NoteSummary& note,
                            const std::string& folder) {

    if (app.library.IsOnServer(note.id)) {

        return "Only notes on this computer can be moved";
    }

    if (folder == note.folderId) {

        return "It's already in that folder";
    }

    std::string name = note.id.substr(
        note.id.rfind('/') == std::string::npos ? 0 : note.id.rfind('/') + 1);
    std::string dest = (folder.empty() ? "" : folder + "/") + name;

    if (!DiskNoteSource::IsSafeNoteId(dest)) {

        return "Cannot use that folder";
    }

    if (CopyNameTaken(app, dest)) {

        return "A note of the same name already exists in that folder. Please "
               "rename one of the files and try again";
    }

    std::string title = note.title;

    if (app.MoveNote(note.id, folder).empty()) {

        return "Couldn't move the note. Check the folder permissions";
    }

    gMoveNotice = "Moved \"" + title + "\" to " +
                  (folder.empty() ? std::string("My Library") : folder) + ".";
    ShowCopyDestination(app, false, folder);
    return "";
}

static void DrawMoveDialog(App& app) {

    if (gMove.askToOpen) {

        ImGui::OpenPopup("Move note");
        gMove.askToOpen = false;
    }

    ImGui::SetNextWindowSize(ImVec2(420, 0));

    if (!ImGui::BeginPopupModal("Move note", nullptr,
                                ImGuiWindowFlags_NoResize)) {

        return;
    }

    const NoteSummary* note = app.library.FindNote(gMove.noteId);

    if (!note) {

        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    ImGui::TextWrapped("Move \"%s\" to:", note->title.c_str());
    std::vector<std::pair<const Folder*, int>> folders;
    ListFolders(app, "", 0, folders);

    ImGui::BeginChild("##move-folders", ImVec2(0, 220), true);

    if (ImGui::Selectable("My Library", gMove.folder.empty())) {

        gMove.folder.clear();
    }

    for (const auto& [folder, depth] : folders) {

        ImGui::PushID(folder->id.c_str());
        ImGui::Indent(14.0 * (depth + 1));

        if (ImGui::Selectable(folder->name.c_str(),
                              gMove.folder == folder->id)) {

            gMove.folder = folder->id;
        }

        ImGui::Unindent(14.0 * (depth + 1));
        ImGui::PopID();
    }

    ImGui::EndChild();

    bool same = gMove.folder == note->folderId;
    ImGui::BeginDisabled(same);
    bool move = ImGui::Button("Move");
    ImGui::EndDisabled();
    ImGui::SameLine();

    bool cancel =
        ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);

    if (same) {

        ImGui::TextDisabled("It's already in that folder");
    }

    if (!gMove.error.empty()) {

        ImGui::TextWrapped("%s", gMove.error.c_str());
    }

    if (move) {

        gMove.error = MoveNote(app, *note, gMove.folder);

        if (gMove.error.empty()) {

            gMove.noteId.clear();
            ImGui::CloseCurrentPopup();
        }

    } else if (cancel) {

        gMove.noteId.clear();
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

// What can be done to a note besides opening it. Notes shared with the
// user can only be deleted by their owner
static void DrawNoteMenu(App& app, const NoteSummary& note) {
    if (!ImGui::BeginPopup("##note-menu")) {
        return;
    }
    Library& library = app.library;
    bool cloudOnly = library.IsCloudOnly(note.id);
    bool onDevice = !library.IsOnServer(note.id);
    if (library.IsOnServer(note.id) && !cloudOnly) {
        ImGui::TextDisabled("Only the owner can delete this note");
    }
    bool shared = library.IsOnServer(note.id) && !cloudOnly;
    bool inCloud = library.IsInCloud(note.id) || shared;
    bool canCopyLocal = onDevice && UsingDisk(app);
    bool canCopyCloud = inCloud && app.server.Ready();
    if ((canCopyLocal || inCloud) &&
        ImGui::MenuItem("Copy...", nullptr, false,
                        (canCopyLocal || canCopyCloud) &&
                            !app.libraryUi.copying.task.valid())) {
        AskToCopy(app, &note,
                  canCopyCloud
                      ? (shared ? CopyUi::Kind::Shared : CopyUi::Kind::Owned)
                      : CopyUi::Kind::Local);
    }
    if (onDevice && UsingDisk(app) && ImGui::MenuItem("Move to folder...")) {
        AskToMove(note);
    }
    if (cloudOnly && ImGui::MenuItem("Download to this computer")) {
        app.OpenNote(note.id);
    }
    if (onDevice && ImGui::MenuItem("Delete from this computer...")) {
        AskToDelete(app, note, false);
    }
    if (library.IsInCloud(note.id) &&
        ImGui::MenuItem("Delete from cloud...", nullptr, false,
                        app.server.Ready() &&
                            !app.libraryUi.cloudDelete.valid())) {
        AskToDelete(app, note, true);
    }
    ImGui::EndPopup();
}

// Right after the card or row's button: a right click opens the menu,
// and hovering says where the note is from
static void NoteItemExtras(App& app, const NoteSummary& note) {
    ImGui::OpenPopupOnItemClick("##note-menu",
                                ImGuiPopupFlags_MouseButtonRight);
    if (app.library.IsCloudOnly(note.id)) {
        ImGui::SetItemTooltip("Only in your cloud. Open it to download it to "
                              "this computer");
    } else if (app.library.IsOnServer(note.id)) {
        ImGui::SetItemTooltip(note.viewOnly ? "Shared with you to view"
                                            : "Shared with you to edit");
    }
}

// Three dots that open the note's menu, shown while the card is hovered
// or the menu is open
static void DrawMenuButton(App& app, ImVec2 center, bool cardHovered,
                           const NoteSummary& note) {
    ImGui::SetCursorScreenPos(ImVec2(center.x - 12, center.y - 12));
    if (ImGui::InvisibleButton("##more", ImVec2(24, 24))) {
        ImGui::OpenPopup("##note-menu");
    }
    bool hovered = ImGui::IsItemHovered();
    bool open = ImGui::IsPopupOpen("##note-menu");
    if (cardHovered || hovered || open) {
        ImU32 color = hovered || open ? Palette::Accent : Palette::TextMuted;
        for (int i = -1; i <= 1; i++) {
            ImGui::GetWindowDrawList()->AddCircleFilled(
                ImVec2(center.x + i * 5.0f, center.y), 1.8f, color);
        }
    }
    ui::Tooltip("More");
    DrawNoteMenu(app, note);
}

static void DrawCopySource(App& app, ImDrawList* draw, ImVec2 pos, float width,
                           const NoteCopyInfo& source, bool hovered) {
    if (width <= 0) {
        return;
    }
    std::string attribution =
        " from " + source.fileName + " by " + source.owner;
    std::string label = "Copied";
    if (!source.copyTime.empty()) {
        label += " on " + source.copyTime.substr(0, 10);
    }
    label += attribution;
    std::string visible = ui::Ellipsize(app.fonts.small, label, width);
    ui::DrawText(draw, app.fonts.small, pos, Palette::TextMuted,
                 visible.c_str());
    float height = ui::Measure(app.fonts.small, label.c_str()).y;
    if (hovered && (visible != label || !source.copyTime.empty()) &&
        ImGui::IsMouseHoveringRect(pos,
                                   ImVec2(pos.x + width, pos.y + height))) {
        if (!source.copyTime.empty()) {
            std::string timestamp = source.copyTime;
            timestamp[10] = ' ';
            if (timestamp.back() == 'Z') {
                timestamp.replace(timestamp.size() - 1, 1, " UTC");
            }
            label = "Copied on " + timestamp + attribution;
        }
        ImGui::SetTooltip("%s", label.c_str());
    }
}

static void DrawCard(App& app, ImVec2 pos, float width,
                     const NoteSummary& note) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImGui::PushID(note.id.c_str());

    // The card opens the note. The star sits on top and takes its own clicks
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();
    if (ImGui::InvisibleButton("##card", ImVec2(width, kCardHeight))) {
        app.OpenNote(note.id);
    }
    NoteItemExtras(app, note);
    bool hovered = ImGui::IsItemHovered();

    ImVec2 end(pos.x + width, pos.y + kCardHeight);
    draw->AddRectFilled(ImVec2(pos.x, pos.y + 2), ImVec2(end.x, end.y + 2),
                        Palette::Shadow, 10);
    draw->AddRectFilled(pos, end, Palette::CardBg, 10);
    draw->AddRect(pos, end, hovered ? Palette::Accent : Palette::CardBorder,
                  10);

    float inner = width - 32;
    DrawBadge(app, draw, ImVec2(pos.x + 16, pos.y + 16), note);
    std::string title =
        ui::Ellipsize(app.fonts.cardTitle, note.title, inner - 52);
    ui::DrawText(draw, app.fonts.cardTitle, ImVec2(pos.x + 16, pos.y + 40),
                 Palette::Text, title.c_str());
    DrawPreview(app, draw, ImVec2(pos.x + 16, pos.y + 74), ImVec2(inner, 70));
    if (const auto* source = app.library.CopySource(note.id)) {
        DrawCopySource(app, draw, ImVec2(pos.x + 16, pos.y + 153), inner,
                       *source, hovered);
    }
    float footerY = pos.y + kCardHeight - 30;
    float textStart = DrawFooterRight(
        app, draw, ImVec2(pos.x + width - 16, footerY + 1), note);
    DrawTags(app, draw, ImVec2(pos.x + 16, footerY), textStart - 8, note);
    DrawFavoriteStar(app, ImVec2(pos.x + width - 24, pos.y + 24), hovered,
                     note);
    DrawMenuButton(app, ImVec2(pos.x + width - 52, pos.y + 24), hovered, note);
    ImGui::PopID();
}

static void DrawRow(App& app, ImVec2 pos, float width,
                    const NoteSummary& note) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImGui::PushID(note.id.c_str());
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();
    if (ImGui::InvisibleButton("##row", ImVec2(width, kRowHeight - 8))) {
        app.OpenNote(note.id);
    }
    NoteItemExtras(app, note);
    bool hovered = ImGui::IsItemHovered();

    ImVec2 end(pos.x + width, pos.y + kRowHeight - 8);
    draw->AddRectFilled(pos, end, Palette::CardBg, 8);
    draw->AddRect(pos, end, hovered ? Palette::Accent : Palette::CardBorder, 8);
    const auto* source = app.library.CopySource(note.id);
    float metadataY = pos.y + (source ? 6 : 14);
    ui::DrawText(
        draw, app.fonts.medium, ImVec2(pos.x + 44, metadataY), Palette::Text,
        ui::Ellipsize(app.fonts.medium, note.title, width * 0.35f).c_str());
    float textStart =
        DrawFooterRight(app, draw, ImVec2(end.x - 44, metadataY + 1), note);
    DrawTags(app, draw, ImVec2(pos.x + 60 + width * 0.35f, metadataY),
             textStart - 8, note);
    if (source) {
        DrawCopySource(app, draw, ImVec2(pos.x + 44, pos.y + 27), width - 88,
                       *source, hovered);
    }
    DrawFavoriteStar(app, ImVec2(pos.x + 22, pos.y + 24), hovered, note);
    DrawMenuButton(app, ImVec2(end.x - 22, pos.y + (kRowHeight - 8) / 2),
                   hovered, note);
    ImGui::PopID();
}

static void DrawNotes(App& app, float width,
                      const std::vector<const NoteSummary*>& notes) {
    ImVec2 start = ImGui::GetCursorScreenPos();
    if (notes.empty()) {
        bool filtered = !app.libraryUi.query.search.empty() ||
                        !app.libraryUi.query.tag.empty() ||
                        app.libraryUi.query.view != LibraryView::All;
        bool cloud = app.libraryUi.query.view == LibraryView::Cloud &&
                     app.libraryUi.query.search.empty() &&
                     app.libraryUi.query.tag.empty();
        ui::DrawText(ImGui::GetWindowDrawList(), app.fonts.body,
                     ImVec2(start.x, start.y + 8), Palette::TextMuted,
                     cloud      ? "No notes in your cloud yet. Use Save to "
                                  "cloud in a note to add one"
                     : filtered ? "No notes match these filters"
                                : "No notes here yet");
        ImGui::Dummy(ImVec2(width, 40));
        return;
    }

    if (!app.libraryUi.grid) {
        for (size_t i = 0; i < notes.size(); i++) {
            DrawRow(app, ImVec2(start.x, start.y + i * kRowHeight), width,
                    *notes[i]);
        }
        ImGui::SetCursorScreenPos(
            ImVec2(start.x, start.y + notes.size() * kRowHeight));
        ImGui::Dummy(ImVec2(width, kPad));
        return;
    }

    // As many columns as fit, and the cards stretch to fill the row
    constexpr float kGap = 20.0f;
    constexpr float kMinCard = 280.0f;
    int columns =
        std::max(1, static_cast<int>((width + kGap) / (kMinCard + kGap)));
    float cardWidth = (width - kGap * (columns - 1)) / columns;
    for (size_t i = 0; i < notes.size(); i++) {
        int column = static_cast<int>(i) % columns;
        int row = static_cast<int>(i) / columns;
        DrawCard(app,
                 ImVec2(start.x + column * (cardWidth + kGap),
                        start.y + row * (kCardHeight + kGap)),
                 cardWidth, *notes[i]);
    }
    int rows = static_cast<int>(notes.size() + columns - 1) / columns;
    ImGui::SetCursorScreenPos(
        ImVec2(start.x, start.y + rows * (kCardHeight + kGap)));
    ImGui::Dummy(ImVec2(width, kPad));
}

// Shared with Me and My Cloud come from the server, asked for when the
// library first shows and each time either view is picked
static void UpdateSharedNotes(App& app) {
    LibraryUi& ui = app.libraryUi;
    if (ui.sharedFetch.valid() && ui.sharedFetch.wait_for(std::chrono::seconds(
                                      0)) == std::future_status::ready) {
        SharedFetch result = ui.sharedFetch.get();
        ui.sharedError = result.error;
        if (result.error.empty()) {
            app.library.SetSharedNotes(std::move(result.notes));
            app.library.SetCloudNotes(std::move(result.ownFiles),
                                      std::move(result.copySources));
        }
    }
    if (!ui.refreshShared || !app.server.Ready() || ui.sharedFetch.valid()) {
        return;
    }
    ui.refreshShared = false;
    ui.sharedFetch = std::async(std::launch::async, [server = app.server] {
        SharedFetch result;
        result.error = FetchSharedNotes(server, result.notes, &result.ownFiles,
                                        &result.copySources);
        return result;
    });
}

// A downloaded note becomes a canvas, which OpenNote then opens like
// any other
static void FinishDownload(App& app) {
    if (!app.download.valid() || app.download.wait_for(std::chrono::seconds(
                                     0)) != std::future_status::ready) {
        return;
    }
    NoteDownload result = app.download.get();
    const NoteSummary* note = app.library.FindNote(result.id);
    if (!note) {
        return; // unshared while it downloaded
    }
    // The user's own note is saved into the notes folder, then opens
    // from there
    if (result.own) {
        std::string id;
        if (result.error.empty()) {
            id = app.library.SaveCloudCopy(result.id, result.bytes);
            if (id.empty()) {
                result.error = "it couldn't be saved in the notes folder";
            }
        }
        if (!result.error.empty()) {
            app.downloadError =
                "Couldn't download " + note->title + ": " + result.error;
            return;
        }
        app.OpenNote(id);
        return;
    }
    if (result.error.empty()) {
        auto [canvas, added] = app.editorUi.canvases.try_emplace(result.id);
        NoteSummary stored;
        std::vector<Comment> comments;
        if (ReadNoteBytes(result.bytes, stored, &canvas->second.GetTree(),
                          &comments)) {
            canvas->second.Replay();
            canvas->second.Comments().Load(std::move(comments));
            canvas->second.MarkSaved();
            // The listing doesn't say how the owner's pages look
            app.library.SetBackground(result.id, stored.background);
        } else {
            app.editorUi.canvases.erase(canvas);
            result.error = "the file couldn't be read";
        }
    }
    if (!result.error.empty()) {
        app.downloadError =
            "Couldn't open " + note->title + ": " + result.error;
        return;
    }
    app.OpenNote(result.id);
}

// Says what deleting the note from here or the cloud loses, and does
// it once confirmed
static void DrawDeleteDialog(App& app) {
    LibraryUi& ui = app.libraryUi;
    if (ui.openDeleteDialog) {
        ImGui::OpenPopup("Delete note?");
        ui.openDeleteDialog = false;
    }
    ImGui::SetNextWindowSize(ImVec2(440, 0));
    if (!ImGui::BeginPopupModal("Delete note?", nullptr,
                                ImGuiWindowFlags_NoResize)) {
        return;
    }
    const NoteSummary* note = app.library.FindNote(ui.deleteNoteId);
    if (!note) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    bool cloud = ui.deleteFromCloud;
    std::string question = "Delete \"" + note->title + "\" from " +
                           (cloud ? "the cloud?" : "this computer?");
    ImGui::TextWrapped("%s", question.c_str());
    ImGui::Spacing();

    std::string detail;
    if (cloud) {
        detail = "People you shared it with lose access, and its public link "
                 "stops working. ";
        detail += app.library.IsCloudOnly(note->id)
                      ? "There's no copy on this computer, so this can't "
                        "be undone."
                      : "The copy on this computer stays.";
    } else {
        detail = app.library.IsInCloud(note->id)
                     ? "The copy in the cloud stays, and you can download it "
                       "again from My Cloud."
                     : "It isn't saved to the cloud, so this can't be "
                       "undone.";
        auto canvas = app.editorUi.canvases.find(note->id);
        if (canvas != app.editorUi.canvases.end() &&
            !canvas->second.IsSaved()) {
            detail += " Its unsaved changes are lost too.";
        }
    }
    ImGui::PushStyleColor(ImGuiCol_Text,
                          ImGui::ColorConvertU32ToFloat4(Palette::TextMuted));
    ImGui::TextWrapped("%s", detail.c_str());
    ImGui::PopStyleColor();
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Button,
                          ImGui::ColorConvertU32ToFloat4(Palette::Error));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                          ImGui::ColorConvertU32ToFloat4(Palette::Error));
    ImGui::PushStyleColor(ImGuiCol_Text,
                          ImGui::ColorConvertU32ToFloat4(Palette::White));
    bool confirmed = ImGui::Button("Delete");
    ImGui::PopStyleColor(3);
    ImGui::SameLine();
    bool cancelled =
        ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);

    if (confirmed) {
        std::string id = note->id;
        if (cloud) {
            app.DeleteCloudCopy(id);
        } else if (!app.DeleteLocalNote(id)) {
            ui.deleteError = "Couldn't delete the note file";
        } else {
            ui.deleteError.clear();
        }
    }
    if (confirmed || cancelled) {
        ui.deleteNoteId.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawLibraryScreen(App& app) {
    UpdateSharedNotes(app);
    FinishDownload(app);
    app.FinishCloudDelete();
    ContentArea area = DrawSidebar(app);

    ImVec2 size = ImGui::GetWindowSize();
    ImVec2 origin = area.origin;
    float width = area.width;

    float header = DrawHeader(app, origin, width);
    float bar = DrawFilterBar(app, ImVec2(origin.x, origin.y + header), width);

    LibraryQuery& query = app.libraryUi.query;
    query.now = app.now;
    std::vector<const NoteSummary*> notes = app.library.Query(query);

    // Scrolling content below the bars
    float top = header + bar;
    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + top));
    ImGui::BeginChild("##library-content", ImVec2(width, size.y - top));
    ImGui::SetCursorPos(ImVec2(kPad, 22));
    float inner = ImGui::GetContentRegionAvail().x - kPad;
    DrawBreadcrumbs(app);
    if (!app.libraryUi.copying.notice.empty()) {
        ImGui::SetCursorPosX(kPad);
        ImGui::TextWrapped("%s", app.libraryUi.copying.notice.c_str());
        if (app.libraryUi.copying.cloudNotice &&
            !app.libraryUi.sharedError.empty()) {
            ImGui::SetCursorPosX(kPad);
            ImGui::TextWrapped(
                "The copy was created, but the list could not be refreshed.");
            ImGui::SetCursorPosX(kPad);
            if (ImGui::Button("Refresh notes"))
                app.libraryUi.refreshShared = true;
        }
    }
    if (!gMoveNotice.empty()) {
        ImGui::SetCursorPosX(kPad);
        ImGui::TextWrapped("%s", gMoveNotice.c_str());
    }
    if (query.view == LibraryView::Shared || query.view == LibraryView::Cloud) {
        const std::string& error = app.libraryUi.sharedError;
        ImGui::SetCursorPosX(kPad);
        if (!app.server.Ready()) {
            ImGui::TextColored(
                ImGui::ColorConvertU32ToFloat4(Palette::TextMuted), "%s",
                query.view == LibraryView::Shared
                    ? "Sign in to see the notes shared with you."
                    : "Sign in to see your notes in the cloud.");
        } else if (!error.empty()) {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                               "%s", error.c_str());
        }
    }
    if (app.libraryUi.cloudDelete.valid() ||
        !app.libraryUi.deleteError.empty()) {
        bool deleting = app.libraryUi.cloudDelete.valid();
        ImGui::SetCursorPosX(kPad);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(
                               deleting ? Palette::TextMuted : Palette::Error),
                           "%s",
                           deleting ? "Deleting from the cloud..."
                                    : app.libraryUi.deleteError.c_str());
    }
    if (app.download.valid() || !app.downloadError.empty()) {
        ImGui::SetCursorPosX(kPad);
        ImGui::TextColored(
            ImGui::ColorConvertU32ToFloat4(
                app.download.valid() ? Palette::TextMuted : Palette::Error),
            "%s",
            app.download.valid() ? "Downloading the note..."
                                 : app.downloadError.c_str());
    }
    ImGui::SetCursorPosX(kPad);
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::SetCursorPosX(kPad);
    // Folders only make sense when browsing, not in a view or a search
    if (query.view == LibraryView::All && query.search.empty() &&
        query.tag.empty()) {
        DrawFolders(app, inner);
        ImGui::SetCursorPosX(kPad);
    }
    DrawNotes(app, inner, notes);
    ImGui::EndChild();
    DrawDeleteDialog(app);
    DrawCopyDialog(app);
    DrawMoveDialog(app);
}
