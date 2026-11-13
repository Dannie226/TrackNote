#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include <algorithm>
#include <string>

// The app's settings, one tab per kind. Each tab's contents are their
// own function, so the editor can later show a tab in a floating window.
// The account's settings are on the Account screen (AccountScreen.cpp)

static constexpr float kSidebarWidth = 210.0f;
static constexpr float kHeaderHeight = 88.0f;
static constexpr float kPad = 32.0f;
static constexpr float kCardWidth = 520.0f;

// A checkbox with a muted line under it saying what it does
static void Option(const char* label, bool* value, const char* help) {
    float indent =
        ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::Checkbox(label, value);
    ImGui::Indent(indent);
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::TextMuted);
    ImGui::TextWrapped("%s", help);
    ImGui::PopStyleColor();
    ImGui::Unindent(indent);
    ImGui::Dummy(ImVec2(0, 2));
}

// Cloud autosave needs the server, so it can't be changed while signed
// out. Asking before the app closes is always on, so it's shown checked
// and can't be turned off
void DrawSavingSettings(App& app) {
    AppSettings& settings = app.settings;
    Option("Autosave to this device", &settings.autosaveLocal,
           "Saves the open note on this computer when you stop editing.");

    bool signedIn = app.server.Ready();
    ImGui::BeginDisabled(!signedIn);
    Option("Autosave to the cloud", &settings.autosaveCloud,
           signedIn ? "Uploads the open note to your account when you stop "
                      "editing."
                    : "Sign in to autosave to the cloud.");
    ImGui::EndDisabled();

    Option("Ask to save when going back to the library",
           &settings.promptOnExitToLibrary,
           "Asks to save, not save, or cancel when you leave a note with "
           "unsaved changes.");

    bool alwaysOn = true;
    ImGui::BeginDisabled();
    Option("Ask to save when closing TrackNote", &alwaysOn,
           "Always on, so closing the app never loses unsaved changes.");
    ImGui::EndDisabled();
}

void DrawShortcutSettings(App& app) {
    DrawShortcutTable(app.editorUi.shortcuts);
}

// The trackpad area stays in the editor, since it takes the canvas's shape
void DrawTrackpadSettings(App& app) {
    DrawKeyOptions(app.editorUi.drawKey);
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::TextMuted);
    ImGui::TextWrapped("The part of the trackpad that maps onto the canvas "
                       "is set in the editor, with the trackpad area button "
                       "next to Drawing mode.");
    ImGui::PopStyleColor();
}

void OpenSettings(App& app, SettingsTab tab) {
    app.screen = Screen::Settings;
    app.settingsUi.tab = tab;
    app.settingsUi.jump = true;
}

struct TabInfo {
    SettingsTab tab;
    const char* icon;
    const char* name;
    const char* subtitle;
    void (*draw)(App&);
};

// Same order as SettingsTab
static const TabInfo kTabs[] = {
    {SettingsTab::Saving, Icon::Save, "Saving",
     "Save your notes for you, and ask before unsaved changes are lost.",
     DrawSavingSettings},
    {SettingsTab::Shortcuts, Icon::Keyboard, "Shortcuts",
     "Keys for the editor's tools and modes. Change one, then press the "
     "new key.",
     DrawShortcutSettings},
    {SettingsTab::Trackpad, Icon::Touchpad, "Trackpad",
     "How the trackpad draws with the absolute tracking app.",
     DrawTrackpadSettings},
};

// One tab item per setting kind, its contents in a card. A jump from
// OpenSettings selects its tab once, then clicks pick tabs as usual
static void DrawTabs(App& app, float cardWidth) {
    SettingsUi& ui = app.settingsUi;
    if (!ImGui::BeginTabBar("##settings-tabs")) {
        return;
    }
    for (const TabInfo& info : kTabs) {
        std::string label = std::string(info.icon) + "  " + info.name +
                            "###" + info.name;
        ImGuiTabItemFlags flags = ui.jump && ui.tab == info.tab
                                      ? ImGuiTabItemFlags_SetSelected
                                      : ImGuiTabItemFlags_None;
        if (!ImGui::BeginTabItem(label.c_str(), nullptr, flags)) {
            continue;
        }
        ui.tab = info.tab;
        ImGui::Dummy(ImVec2(0, 12));
        std::string id = std::string("##card-") + info.name;
        ui::BeginCard(app.fonts, id.c_str(), info.name, info.subtitle,
                      cardWidth);
        info.draw(app);
        ui::EndCard();
        ImGui::EndTabItem();
    }
    ui.jump = false;
    ImGui::EndTabBar();

    // A key change waits for the next key press, which shouldn't land
    // once its table is out of sight
    if (ui.tab != SettingsTab::Shortcuts) {
        app.editorUi.shortcuts.rebinding = -1;
    }
}

void DrawSettingsScreen(App& app) {
    DrawSidebar(app, kSidebarWidth);

    ImVec2 window = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    ImVec2 origin(window.x + kSidebarWidth, window.y);
    float width = size.x - kSidebarWidth;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin,
                        ImVec2(origin.x + width, origin.y + kHeaderHeight),
                        Palette::HeaderBg);
    ui::DrawText(draw, app.fonts.heading,
                 ImVec2(origin.x + kPad, origin.y + 24), Palette::Text,
                 "Settings");
    ui::DrawText(draw, app.fonts.body, ImVec2(origin.x + kPad, origin.y + 52),
                 Palette::TextMuted,
                 "Saving, shortcuts and the trackpad.");

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + kHeaderHeight));
    ImGui::BeginChild("##settings-content",
                      ImVec2(width, size.y - kHeaderHeight));
    float cardWidth = std::min(kCardWidth, width - kPad * 2);
    ImGui::SetCursorPos(ImVec2(kPad, 24));
    ImGui::BeginGroup();
    DrawTabs(app, cardWidth);
    ImGui::EndGroup();
    ImGui::EndChild();
}
