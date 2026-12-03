#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include "account/Account.hpp"

#include <string>

static constexpr float kRowHeight = 32.0f;
static constexpr float kFullWidth = 210.0f;
static constexpr float kCollapsedWidth = 64.0f;

// Collapsed, an item is only its icon, so its label is the tooltip
static bool NavItem(App& app, float width, const char* id, const char* icon,
                    const char* label, bool active, bool enabled) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 size(width, 38);
    bool collapsed = app.settings.sidebarCollapsed;
    ImGui::BeginDisabled(!enabled);
    bool clicked = ImGui::InvisibleButton(id, size);
    bool hovered = ImGui::IsItemHovered();
    ImGui::EndDisabled();
    if (collapsed) {
        ui::Tooltip(label);
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (active || hovered) {
        draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                            Palette::SidebarActive, 8);
    }
    ImU32 color = !enabled ? Palette::Rgb(0x5E5B66)
                  : active ? Palette::White
                           : Palette::SidebarText;
    float iconX =
        collapsed ? pos.x + (width - ui::Measure(app.fonts.medium, icon).x) / 2
                  : pos.x + 14;
    ui::DrawText(draw, app.fonts.medium, ImVec2(iconX, pos.y + 10),
                 active ? Palette::AccentLight : color, icon);
    if (!collapsed) {
        ui::DrawText(draw, app.fonts.medium, ImVec2(pos.x + 42, pos.y + 10),
                     color, label);
    }
    return clicked;
}

// Every folder, indented under its parent. Clicking one opens it
static void DrawFolderRows(App& app, const std::string& parentId, int depth,
                           float width) {
    LibraryQuery& query = app.libraryUi.query;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    for (const Folder* folder : app.library.ChildFolders(parentId)) {
        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::PushID(folder->id.c_str());
        bool clicked =
            ImGui::InvisibleButton("##folder", ImVec2(width, kRowHeight - 4));
        bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        bool active = app.screen == Screen::Library &&
                      query.view == LibraryView::All &&
                      query.folderId == folder->id;
        if (clicked) {
            query.folderId = folder->id;
            query.view = LibraryView::All;
            app.screen = Screen::Library;
        }

        if (active || hovered) {
            draw->AddRectFilled(pos,
                                ImVec2(pos.x + width, pos.y + kRowHeight - 4),
                                Palette::SidebarActive, 6);
        }
        float x = pos.x + 14 + depth * 16;
        ImU32 color = active ? Palette::White : Palette::SidebarText;
        ui::DrawText(draw, app.fonts.small, ImVec2(x, pos.y + 8),
                     active ? Palette::AccentLight : color, Icon::Folder);
        std::string count = std::to_string(app.library.CountNotes(folder->id));
        float countWidth = ui::Measure(app.fonts.small, count.c_str()).x;
        std::string name = ui::Ellipsize(app.fonts.small, folder->name,
                                         pos.x + width - x - countWidth - 40);
        ui::DrawText(draw, app.fonts.small, ImVec2(x + 22, pos.y + 8), color,
                     name.c_str());
        ui::DrawText(draw, app.fonts.small,
                     ImVec2(pos.x + width - 12 - countWidth, pos.y + 8),
                     Palette::Rgb(0x6E6B78), count.c_str());

        DrawFolderRows(app, folder->id, depth + 1, width);
    }
}

// Collapses the sidebar to its icons, or expands it again. The icon
// points the way the sidebar will go
static void DrawCollapseButton(App& app, ImVec2 pos) {
    AppSettings& settings = app.settings;
    bool right = settings.sidebarSide == SidebarSide::Right;
    const char* icon =
        settings.sidebarCollapsed
            ? (right ? Icon::PanelRightOpen : Icon::PanelLeftOpen)
            : (right ? Icon::PanelRightClose : Icon::PanelLeftClose);
    ImGui::SetCursorScreenPos(pos);
    float size = 28;
    if (ui::IconButton("##collapse-sidebar", app.fonts.medium, icon,
                       ImVec2(size, size), false,
                       settings.sidebarCollapsed ? "Expand the sidebar"
                                                 : "Collapse the sidebar",
                       Palette::SidebarText)) {
        settings.sidebarCollapsed = !settings.sidebarCollapsed;
    }
}

ContentArea DrawSidebar(App& app) {
    ImVec2 window = ImGui::GetWindowPos();
    float windowWidth = ImGui::GetWindowWidth();
    float height = ImGui::GetWindowHeight();
    bool collapsed = app.settings.sidebarCollapsed;
    bool right = app.settings.sidebarSide == SidebarSide::Right;
    float width = collapsed ? kCollapsedWidth : kFullWidth;
    ImVec2 origin(right ? window.x + windowWidth - width : window.x, window.y);
    ContentArea content = {
        ImVec2(right ? window.x : window.x + width, window.y),
        windowWidth - width};

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height),
                        Palette::SidebarBg);

    const Person& user = app.library.GetCurrentUser();
    std::string name = app.UserName();
    std::string firstName = FirstName(name);
    if (collapsed) {
        DrawCollapseButton(app,
                           ImVec2(origin.x + (width - 28) / 2, origin.y + 24));
    } else {
        ui::DrawText(draw, app.fonts.heading,
                     ImVec2(origin.x + 20, origin.y + 22), Palette::White,
                     "TrackNote");
        ui::DrawText(draw, app.fonts.small,
                     ImVec2(origin.x + 20, origin.y + 48), Palette::SidebarText,
                     (firstName + "'s Workspace").c_str());
        DrawCollapseButton(app, ImVec2(origin.x + width - 42, origin.y + 22));
    }

    // Anything that runs down behind the account footer is clipped away, so
    // it can't be seen or clicked there
    float footerY = origin.y + height - 72;
    ImGui::PushClipRect(origin, ImVec2(origin.x + width, footerY), true);
    float itemWidth = width - (collapsed ? 16 : 28);
    ImGui::SetCursorScreenPos(
        ImVec2(origin.x + (width - itemWidth) / 2, origin.y + 86));
    ImGui::BeginGroup();

    // Active Note goes back to the last note opened
    bool hasNote = app.library.FindNote(app.openNoteId) != nullptr;
    if (NavItem(app, itemWidth, "##nav-note", Icon::BookOpen, "Active Note",
                app.screen == Screen::Editor, hasNote)) {
        app.OpenNote(app.openNoteId);
    }
    if (!hasNote) {
        ui::Tooltip("Open a note from the library first");
    }
    if (NavItem(app, itemWidth, "##nav-library", Icon::Library, "My Library",
                app.screen == Screen::Library, true)) {
        app.screen = Screen::Library;
    }
    if (NavItem(app, itemWidth, "##nav-overlay", Icon::ScreenShare,
                "Draw on Screen", app.overlayUi.show, true)) {
        app.overlayUi.Toggle();
    }
    std::string overlayTip =
        "Draw over anything on your screen (" +
        ShortcutName(app.editorUi.shortcuts, kShortcutOverlay) + ")";
    ui::Tooltip(overlayTip.c_str());
    if (NavItem(app, itemWidth, "##nav-market", Icon::Store, "Plugin Market",
                app.screen == Screen::Marketplace, true)) {
        app.screen = Screen::Marketplace;
    }
    if (NavItem(app, itemWidth, "##nav-plugins", Icon::Package,
                "Installed Plugins", app.screen == Screen::Plugins, true)) {
        app.screen = Screen::Plugins;
    }
    if (NavItem(app, itemWidth, "##nav-manual", Icon::Manual, "Manual",
                app.screen == Screen::Manual, true)) {
        app.screen = Screen::Manual;
    }
    // A red count when plugins have errors or aren't running
    int attention = PluginsNeedingAttention(app);
    if (attention > 0) {
        std::string count = std::to_string(attention);
        ImVec2 item = ImGui::GetItemRectMax();
        float radius = 9;
        // On the icon's corner when there's no label
        ImVec2 center = collapsed ? ImVec2(item.x - 10, item.y - 28)
                                  : ImVec2(item.x - 12 - radius, item.y - 19);
        draw->AddCircleFilled(center, radius, Palette::Error);
        ImVec2 size = ui::Measure(app.fonts.badge, count.c_str());
        ui::DrawText(draw, app.fonts.badge,
                     ImVec2(center.x - size.x / 2, center.y - size.y / 2),
                     Palette::White, count.c_str());
        ui::Tooltip("Plugins with errors, or that aren't running");
    }
    if (NavItem(app, itemWidth, "##nav-settings", Icon::Settings, "Settings",
                app.screen == Screen::Settings, true)) {
        app.screen = Screen::Settings;
    }

    // Folder names don't fit in the icons, and My Library has them too
    if (!collapsed) {
        ImGui::Dummy(ImVec2(0, 8));
        ImVec2 label = ImGui::GetCursorScreenPos();
        ui::DrawText(draw, app.fonts.badge, ImVec2(label.x + 14, label.y),
                     Palette::Rgb(0x6E6B78), "FOLDERS");
        ImGui::Dummy(ImVec2(0, 14));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 2));
        DrawFolderRows(app, "", 0, itemWidth);
        ImGui::PopStyleVar();
    }
    ImGui::EndGroup();
    ImGui::PopClipRect();

    // Account footer, which opens the account settings
    ImGui::SetCursorScreenPos(ImVec2(origin.x, footerY));
    if (ImGui::InvisibleButton("##account", ImVec2(width, 72))) {
        app.screen = Screen::Account;
    }
    bool settings = app.screen == Screen::Account;
    bool hovered = ImGui::IsItemHovered();

    draw->AddRectFilled(
        ImVec2(origin.x, footerY), ImVec2(origin.x + width, origin.y + height),
        settings || hovered ? Palette::SidebarActive : Palette::SidebarBg);
    draw->AddLine(ImVec2(origin.x + 20, footerY),
                  ImVec2(origin.x + width - 20, footerY),
                  Palette::SidebarActive);
    if (collapsed) {
        ui::Tooltip(name.c_str());
        ui::Avatar(draw, app.fonts.small,
                   ImVec2(origin.x + width / 2, footerY + 36), 17, user.id,
                   name);
        return content;
    }
    ui::Avatar(draw, app.fonts.small, ImVec2(origin.x + 38, footerY + 36), 17,
               user.id, name);
    // An email can be longer than the footer, so it's cut before the icon
    draw->PushClipRect(ImVec2(origin.x, footerY),
                       ImVec2(origin.x + width - 40, origin.y + height), true);
    ui::DrawText(draw, app.fonts.medium, ImVec2(origin.x + 66, footerY + 19),
                 Palette::White, name.c_str());
    draw->PopClipRect();
    std::string count = std::to_string(app.library.CountNotes("")) + " Notes";
    ui::DrawText(draw, app.fonts.small, ImVec2(origin.x + 66, footerY + 38),
                 Palette::SidebarText, count.c_str());
    ui::DrawText(
        draw, app.fonts.medium, ImVec2(origin.x + width - 34, footerY + 27),
        settings ? Palette::AccentLight : Palette::SidebarText, Icon::User);
    return content;
}
