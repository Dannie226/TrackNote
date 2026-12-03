#include "./App.hpp"
#include "./Icons.hpp"
#include "./TrackpadAreaWindow.hpp"
#include "./Widgets.hpp"

#include "account/Account.hpp"
#include "auth/Wipe.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cfloat>
#include <string>
#include <vector>

#ifndef _WIN32
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

// The app's settings, one tab per kind, on the Settings screen and in the
// editor's floating Settings window. The account's settings are on the
// Account screen (AccountScreen.cpp)

static constexpr float kHeaderHeight = 88.0f;
static constexpr float kPad = 32.0f;
static constexpr float kCardWidth = 520.0f;
static constexpr float kFieldWidth = 320.0f;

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

    // Only matters with an autosave on, but kept either way
    ImGui::BeginDisabled(!settings.autosaveLocal && !settings.autosaveCloud);
    ImGui::TextUnformatted("Autosave after you stop editing for");
    ImGui::SetNextItemWidth(220);
    ImGui::SliderInt("##autosave-delay", &settings.autosaveDelay,
                     kMinAutosaveDelay, kMaxAutosaveDelay,
                     settings.autosaveDelay == 1 ? "%d second" : "%d seconds",
                     ImGuiSliderFlags_AlwaysClamp);
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::TextMuted);
    ImGui::TextWrapped("Shorter saves more often. Longer waits for a "
                       "real pause, so fewer saves land mid-thought.");
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    ImGui::Dummy(ImVec2(0, 2));

    Option("Ask to save when going back to the library",
           &settings.promptOnExitToLibrary,
           "Asks to save, not save, or cancel when you leave a note with "
           "unsaved changes.");

    bool alwaysOn = true;
    ImGui::BeginDisabled();
    Option("Ask to save when closing TrackNote", &alwaysOn,
           "Always on, so closing the app never loses unsaved changes.");
    ImGui::EndDisabled();

    Option("Crash recovery", &settings.crashRecovery,
           "Keeps a copy of your unsaved changes while you edit. If "
           "TrackNote or your computer crashes, you can restore them the "
           "next time you open TrackNote.");
    if (settings.crashRecovery && app.recovery.Folder().empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           "There's no TrackNote folder to keep copies in");
    } else if (settings.crashRecovery && !app.recoveryError.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           "%s", app.recoveryError.c_str());
    }
}

void DrawShortcutSettings(App& app) {
    DrawShortcutTable(app.editorUi.shortcuts);
    // Only the overlay's key works outside the editor
    const std::string& problem = app.overlayUi.keyProblem;
    std::string text = "\"Draw on screen\": " +
                       (problem.empty() ? "works in every app, even while "
                                          "TrackNote isn't focused"
                                        : problem);
    ImGui::PushTextWrapPos(0.0f);
    if (problem.empty()) {
        ImGui::TextDisabled("%s", text.c_str());
    } else {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Warning),
                           "%s", text.c_str());
    }
    ImGui::PopTextWrapPos();
}

// The absolute tracking app maps the trackpad onto the screen for every
// app, so it's started from here rather than built into the editor
static void DrawTrackingAppButton(TrackingAppLauncher& trackingApp) {
    if (ImGui::Button("Open absolute tracking app")) {
        trackingApp.Open();
    }
    ImGui::SetItemTooltip("Maps the trackpad onto an area of the screen, "
                          "for every app");
    if (!trackingApp.Message().empty()) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", trackingApp.Message().c_str());
    }
}

struct LocalAddress {
    std::string iface;
    std::string ip;
};

// This computer's IPv4 addresses on each network that is up, skipping
// loopback. Asked again every couple of seconds, so a change of network
// shows up without asking the system every frame. Empty on Windows, which
// has no phone input to give an address for
static const std::vector<LocalAddress>& LocalAddresses() {
    static std::vector<LocalAddress> cache;
#ifndef _WIN32
    static double refreshed = -10.0;
    double now = ImGui::GetTime();
    if (now - refreshed < 2.0) {
        return cache;
    }
    refreshed = now;
    cache.clear();

    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) {
        return cache;
    }
    for (ifaddrs* entry = list; entry; entry = entry->ifa_next) {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
            !(entry->ifa_flags & IFF_UP) || (entry->ifa_flags & IFF_LOOPBACK)) {
            continue;
        }
        char text[INET_ADDRSTRLEN];
        const auto* address =
            reinterpret_cast<const sockaddr_in*>(entry->ifa_addr);
        if (inet_ntop(AF_INET, &address->sin_addr, text, sizeof(text))) {
            cache.push_back({entry->ifa_name, text});
        }
    }
    freeifaddrs(list);
#endif
    return cache;
}

// A line of text with a Copy button after it
static void CopyRow(const std::string& text, const std::string& note = "") {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text.c_str());
    if (!note.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           "%s", note.c_str());
    }
    ImGui::SameLine();
    ImGui::PushID(text.c_str());
    if (ImGui::SmallButton("Copy")) {
        ImGui::SetClipboardText(text.c_str());
    }
    ImGui::PopID();
}

// What to type in the phone app, and whether it has connected. The tab
// draws the card (or the plain window) around this
void DrawPhoneSettings(App& app) {
    const PhoneLink& phone = app.phoneLink;
    if (!phone.available) {
        ImGui::PushStyleColor(ImGuiCol_Text,
                              phone.error.empty() ? Palette::TextMuted
                                                  : Palette::Error);
        ImGui::TextWrapped("%s", phone.error.empty()
                                     ? "Phone input isn't available on this "
                                       "computer yet."
                                     : phone.error.c_str());
        ImGui::PopStyleColor();
        return;
    }

    ImGui::TextUnformatted("Device address");
    const std::vector<LocalAddress>& addresses = LocalAddresses();
    if (addresses.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           "No network found. Connect to Wi-Fi or "
                           "Ethernet.");
    }
    for (const LocalAddress& address : addresses) {
        CopyRow(address.ip + ":" + std::to_string(phone.port),
                "(" + address.iface + ")");
    }

    ImGui::Dummy(ImVec2(0, 8));
    ImGui::TextUnformatted("Pairing code");
    CopyRow(phone.token);

    ImGui::Dummy(ImVec2(0, 8));
    bool connected = phone.connected && phone.connected();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                       "%s", connected ? "Phone connected"
                                       : "Waiting for a phone");
}

void DrawTrackpadSettings(App& app) {
    DrawKeyOptions(app.editorUi.drawKey);
    ImGui::Dummy(ImVec2(0, 4));
    DrawTrackingAppButton(app.trackingApp);
}

// The Trackpad tab's extra part: the trackpad area in the editor, where
// the canvas gives its shape, and a pointer to it on the screen
static void DrawTrackpadArea(App& app, bool inEditor) {
    if (inEditor) {
        ImGui::Separator();
        DrawTrackpadAreaEditor(app.editorUi, app.input);
        return;
    }
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::TextMuted);
    ImGui::TextWrapped("The part of the trackpad that maps onto the canvas "
                       "is set in a note: open Settings there with the "
                       "trackpad area button next to Drawing mode.");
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
    {SettingsTab::Appearance, Icon::Palette, "Appearance",
     "The theme, accent color, size and layout. Changes show right away.",
     DrawAppearanceSettings},
    {SettingsTab::Phone, Icon::Touchpad, "Phone",
     "Enter an address and the pairing code in the TrackNote phone app. "
     "The phone and this computer need to be on the same network.",
     DrawPhoneSettings},
};

/*
 * One tab item per setting kind. On the screen each tab's contents are
 * in a card; in the editor's window they're plain, under the subtitle.
 * A jump selects ui.tab once, then clicks pick tabs as usual
 */
static void DrawTabs(App& app, SettingsUi& ui, bool inEditor,
                     float cardWidth) {
    // Settings save on their own, so a file that can't be read or written
    // is the one thing to say here
    if (!app.settingsError.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, Palette::Error);
        ImGui::TextWrapped("%s", app.settingsError.c_str());
        ImGui::PopStyleColor();
    }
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
        if (inEditor) {
            ImGui::TextDisabled("%s", info.subtitle);
            ImGui::Separator();
        } else {
            ImGui::Dummy(ImVec2(0, 12));
            std::string id = std::string("##card-") + info.name;
            ui::BeginCard(app.fonts, id.c_str(), info.name, info.subtitle,
                          cardWidth);
        }
        info.draw(app);
        if (info.tab == SettingsTab::Trackpad) {
            DrawTrackpadArea(app, inEditor);
        }
        if (!inEditor) {
            ui::EndCard();
        }
        ImGui::EndTabItem();
    }
    ui.jump = false;
    ImGui::EndTabBar();
}

// A key change waits for the next key press, which shouldn't land once
// its table is out of sight
static void StopRebindingUnlessShown(App& app, bool shown) {
    if (!shown) {
        app.editorUi.shortcuts.rebinding = -1;
    }
}

bool SettingsWindowShows(const EditorUi& ui, SettingsTab tab) {
    return ui.showSettings && !ui.settingsCollapsed &&
           ui.settingsWindow.tab == tab;
}

void ToggleSettingsWindow(EditorUi& ui, SettingsTab tab) {
    if (SettingsWindowShows(ui, tab)) {
        ui.showSettings = false;
        return;
    }
    ui.showSettings = true;
    ui.focusSettings = true;
    ui.settingsWindow.tab = tab;
    ui.settingsWindow.jump = true;
}

void DrawSettingsWindow(App& app) {
    EditorUi& ui = app.editorUi;
    if (!ui.showSettings) {
        StopRebindingUnlessShown(app, false);
        return;
    }
    // One width for every tab so it doesn't jump sideways when switching,
    // wide enough for the trackpad area. The height fits the tab
    ImGui::SetNextWindowSizeConstraints(ImVec2(640, 0), ImVec2(640, FLT_MAX));
    if (ui.focusSettings) {
        ImGui::SetNextWindowCollapsed(false);
        ImGui::SetNextWindowFocus();
        ui.focusSettings = false;
    }
    bool visible = ImGui::Begin("Settings###editor-settings",
                                &ui.showSettings,
                                ImGuiWindowFlags_AlwaysAutoResize);
    ui.settingsCollapsed = ImGui::IsWindowCollapsed();
    if (visible) {
        DrawTabs(app, ui.settingsWindow, true, 0);
    }
    ImGui::End();
    StopRebindingUnlessShown(app, visible && ui.showSettings &&
                                      ui.settingsWindow.tab ==
                                          SettingsTab::Shortcuts);
}

void DrawSettingsScreen(App& app) {
    ContentArea area = DrawSidebar(app);

    ImVec2 size = ImGui::GetWindowSize();
    ImVec2 origin = area.origin;
    float width = area.width;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin,
                        ImVec2(origin.x + width, origin.y + kHeaderHeight),
                        Palette::HeaderBg);
    ui::DrawText(draw, app.fonts.heading,
                 ImVec2(origin.x + kPad, origin.y + 24), Palette::Text,
                 "Settings");
    ui::DrawText(draw, app.fonts.body, ImVec2(origin.x + kPad, origin.y + 52),
                 Palette::TextMuted,
                 "Saving, shortcuts, the trackpad, appearance and phone. "
                 "Changes are kept for next time.");

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + kHeaderHeight));
    ImGui::BeginChild("##settings-content",
                      ImVec2(width, size.y - kHeaderHeight));
    float cardWidth = std::min(kCardWidth, width - kPad * 2);
    ImGui::SetCursorPos(ImVec2(kPad, 24));
    ImGui::BeginGroup();
    DrawTabs(app, app.settingsUi, false, cardWidth);
    ImGui::EndGroup();
    ImGui::EndChild();
    StopRebindingUnlessShown(app,
                             app.settingsUi.tab == SettingsTab::Shortcuts);
}
