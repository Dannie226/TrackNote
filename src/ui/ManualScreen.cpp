#include "./App.hpp"
#include "abstrack/ui/HotkeyEditor.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "ui/Icons.hpp"
#include "ui/Shortcuts.hpp"
#include "ui/Theme.hpp"

#include "../docs/suffix.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

static constexpr float kHeaderHeight = 88.0f;

static void BeginStaticWindow(const char* label, const ImVec2& size,
                              const ImVec2& pos, bool* p_open = nullptr,
                              ImGuiWindowFlags flags = 0) {
    flags |= ImGuiWindowFlags_NoMove;
    flags |= ImGuiWindowFlags_NoResize;
    flags |= ImGuiWindowFlags_NoTitleBar;

    // These fill parts of the screen, so their corners stay square
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::Begin(label, p_open, flags);
    ImGui::PopStyleVar();
    ImGui::SetWindowSize(size, ImGuiCond_Always);
    ImGui::SetWindowPos(pos, ImGuiCond_Always);
}

abstrack::HotkeyEditor defaults = MakeShortcuts();

static void LoadManualFile(ManualUi& ui, const std::string& filename,
                           abstrack::HotkeyEditor& hotkeys) {
    std::ifstream manualFile{TRACKNOTE_ASSETS "/manuals/" + filename};

    if (!manualFile.is_open()) {
        return;
    }

    ManualUi::LineType type;
    std::string line;

    std::vector<std::pair<ManualUi::LineType, size_t>> viewIndices;
    size_t startIndex = 0;

    size_t lineNum = 0;

    // Read full file and do some line parsing for line
    // type (header vs. normal text) + an extra for hotkeys
    while (std::getline(manualFile, line)) {
        lineNum++;

        if (line.size() == 0) {
            if (startIndex == ui.text.size()) {
                continue;
            }

            viewIndices.emplace_back(type, startIndex);
            startIndex = ui.text.size();

            continue;
        }

        size_t lineOffset = 0;
        if (line.find("### ") == 0) {
            type = ManualUi::Header3;
            lineOffset = 4;
        } else if (line.find("## ") == 0) {
            type = ManualUi::Header2;
            lineOffset = 3;
        } else if (line.find("# ") == 0) {
            type = ManualUi::Header1;
            lineOffset = 2;
        } else {
            type = ManualUi::NormalText;
            lineOffset = 0;
        }

        size_t subIndex = 0;

        // Surround keybind substitutions with $

        while (subIndex = line.find('$', lineOffset),
               subIndex != std::string::npos) {
            // Append text up to keybind
            ui.text.append(line.begin() + lineOffset, line.begin() + subIndex);

            // Go past $ for parsing the keybind
            subIndex++;

            // Find keybind end
            size_t keyEndIndex = line.find('$', subIndex);

            if (keyEndIndex == std::string::npos) {
                std::string e;
                e += "Manual File invalid format: Line Number: ";
                e += std::to_string(lineNum);
                e += ". Keybind names must be surrounded on both sides by $";

                throw std::runtime_error(e);
            }

            // Extract keybind name
            std::string name(line.begin() + subIndex,
                             line.begin() + keyEndIndex);

            bool show_defaults = false;

            if (name.find("default.") == 0) {
                name = name.substr(8);
                show_defaults = true;
            }

            // Match keybind name
            int shortcutId = 0;
            if (name == "drawing_mode") {
                shortcutId = ShortcutId::kShortcutDrawingMode;
            } else if (name == "cue") {
                shortcutId = ShortcutId::kShortcutCue;
            } else if (name == "draw") {
                shortcutId = ShortcutId::kShortcutDraw;
            } else if (name == "pen") {
                shortcutId = ShortcutId::kShortcutPen;
            } else if (name == "eraser") {
                shortcutId = ShortcutId::kShortcutEraser;
            } else if (name == "settings") {
                shortcutId = ShortcutId::kShortcutSettings;
            } else if (name == "text") {
                shortcutId = ShortcutId::kShortcutText;
            } else if (name == "lasso") {
                shortcutId = ShortcutId::kShortcutLasso;
            } else if (name == "prev_page") {
                shortcutId = ShortcutId::kShortcutPreviousPage;
            } else if (name == "next_page") {
                shortcutId = ShortcutId::kShortcutNextPage;
            } else if (name == "zoom_in") {
                shortcutId = ShortcutId::kShortcutZoomIn;
            } else if (name == "zoom_out") {
                shortcutId = ShortcutId::kShortcutZoomOut;
            } else if (name == "overlay") {
                shortcutId = ShortcutId::kShortcutOverlay;
            } else {
                std::string e;
                e += "Unknown shortcut name: ";
                e += name;

                throw std::runtime_error(e);
            }

            // Get keybind chord
            std::string keyChord;

            if (show_defaults) {
                keyChord = ShortcutName(defaults, shortcutId);
            } else {
                keyChord = ShortcutName(hotkeys, shortcutId);
            }

            // append keybind
            ui.text.append(keyChord);

            // Go past the ending $ and continue looking
            keyEndIndex++;
            lineOffset = keyEndIndex;
        }

        // No more things to parse for the line, append the rest
        ui.text.append(line.begin() + lineOffset, line.end());
    }

    if (startIndex != ui.text.size()) {
        viewIndices.emplace_back(type, startIndex);
    }

    for (size_t i = 0; i < viewIndices.size(); i++) {
        auto v = viewIndices[i];
        size_t start = v.second;
        size_t end;

        if (i == viewIndices.size() - 1) {
            end = ui.text.size();
        } else {
            end = viewIndices[i + 1].second;
        }

        std::string_view view(ui.text.data() + start, end - start);
        ui.lines.push_back(ManualUi::LineEntry{v.first, view});
    }

    ComputeSuffixArray(ui.text, ui.suffixArray);
}

static void RenderManualPage(ManualUi& ui, Fonts& fonts, ImVec2& size,
                             ImVec2& windowPos) {
    bool needsUpdate = ui.highlighter.InfoNeedsUpdate();

    for (auto& l : ui.lines) {
        float setSize;

        // Push font for whatever type it is
        switch (l.type) {
        case ManualUi::Header1:
            ImGui::PushFont(fonts.heading, 28);
            break;

        case ManualUi::Header2:
            ImGui::PushFont(fonts.heading, 24);
            break;

        case ManualUi::Header3:
            ImGui::PushFont(fonts.heading, 20);
            break;

        case ManualUi::NormalText:
            ImGui::PushFont(fonts.body, 18);
            break;
        }

        if (needsUpdate) {
            ui.highlighter.AddHighlightInfo(l.line);
        }

        // Formatting gets skipped so this is fine to do
        // I just need to cast the size because format strings
        // expect the size to be passed in as an int.
        // This does, in fact, limit me to 2GB lines... I think
        // I will be fine...
        ImGui::TextWrapped("%.*s", (int)l.line.size(), l.line.data());

        // A font always gets pushed, so make sure to always pop it.
        ImGui::PopFont();
    }

    if (ui.searchIndices.size() > 0) {
        ui.highlighter.HighlightText(ui.searchIndices, ui.searchLen,
                                     ui.searchIndex);
    }

    if (ui.shouldScroll) {
        ui.highlighter.ScrollToIndex(ui.searchIndices[ui.searchIndex]);
    }

    ui.shouldScroll = false;

    ImGui::End();
}

static void RenderHeader(App& app, ManualUi& ui, ImVec2& size,
                         ImVec2& windowPos) {
    ImGui::PushStyleColor(ImGuiCol_WindowBg, Palette::HeaderBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(32, 24));
    BeginStaticWindow(
        "##manual-header", ImVec2(size.x, kHeaderHeight), windowPos, nullptr,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    ImGui::PushFont(app.fonts.heading);
    ImGui::Text("TrackNote Manual");
    ImGui::PopFont();

    ImGui::PushFont(app.fonts.body);
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::TextMuted);
    ImGui::Text("One stop shop for all information TrackNote");
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    size.y -= kHeaderHeight;
    windowPos.y += kHeaderHeight;
}

static void RenderSearchBar(ManualUi& ui, ImVec2& size, ImVec2& windowPos) {
    BeginStaticWindow("##manual-search-window", ImVec2(size.x, 0.0), windowPos);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Search");
    ImGui::SameLine();

    if (ui.shouldFocusSearch) {
        ImGui::SetKeyboardFocusHere();
        memset(ui.searchBuf, 0, sizeof(ui.searchBuf));
    }

    ui.shouldFocusSearch = false;

    bool updated = ImGui::InputText("##manual-search", ui.searchBuf,
                                    IM_COUNTOF(ui.searchBuf));

    ImGui::SameLine();
    if (ImGui::Button("Clear Search")) {
        ui.searchLen = 0;
        memset(ui.searchBuf, 0, sizeof(ui.searchBuf));
        ui.searchIndices.clear();
    }

    std::string_view search{ui.searchBuf};

    if (search.size() > 0) {
        if (updated) {
            FindSubstring(search, ui.text, ui.suffixArray, ui.searchIndices);
            ui.searchIndex = 0;
        }

        ImGui::SameLine();
        bool nextButton = ImGui::Button(Icon::SeekDown);
        bool nextKey = ImGui::IsKeyPressed(ImGuiKey_Enter);

        ImGui::SameLine();
        bool prevButton = ImGui::Button(Icon::SeekUp);
        bool prevKey =
            ImGui::IsKeyChordPressed(ImGuiKey_Enter | ImGuiMod_Shift,
                                     ImGuiInputFlags_Repeat, ImGuiKeyOwner_Any);

        if ((prevKey || prevButton) && ui.searchIndices.size() > 0) {
            if (ui.searchIndex > 0) {
                ui.searchIndex--;
            } else {
                ui.searchIndex = ui.searchIndices.size() - 1;
            }

            ui.shouldScroll = true;
        } else if ((nextButton || nextKey) && ui.searchIndices.size() > 0) {
            if (ui.searchIndex < ui.searchIndices.size() - 1) {
                ui.searchIndex++;
            } else {
                ui.searchIndex = 0;
            }

            ui.shouldScroll = true;
        }

        if (ui.searchIndices.size() > 0) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();

            unsigned int t = ui.searchIndices.size();
            unsigned int c = ui.searchIndex + 1;

            ImGui::Text("%u/%u", c, t);
        }
    }

    ui.searchLen = search.size();

    ImVec2 s = ImGui::GetWindowSize();
    ImGui::End();

    size.y -= s.y;
    windowPos.y += s.y;
}

static void LoadManualNames(ManualUi& ui) {
    namespace fs = std::filesystem;

    fs::directory_iterator manuals(TRACKNOTE_ASSETS "/manuals");

    for (auto& e : manuals) {
        if (!e.is_regular_file()) {
            continue;
        }

        if (e.path().extension() != ".man") {
            continue;
        }

        // Paths are wide on Windows, so the name is converted explicitly
        std::string name = e.path().stem().u8string();

        size_t index = name.find('_');

        if (index == std::string::npos) {
            continue;
        }

        std::string n = name.substr(0, index);

        size_t ind = std::atoi(n.c_str());

        ui.manuals.emplace_back(ind, name.substr(index + 1));
    }

    std::sort(
        ui.manuals.begin(), ui.manuals.end(),
        [](const auto& a, const auto& b) -> bool { return a.first < b.first; });
}

static void RenderManualSelector(ManualUi& manualUi,
                                 abstrack::HotkeyEditor& hotkeys, ImVec2& size,
                                 ImVec2& windowPos) {
    BeginStaticWindow("##manual-selector", size, windowPos);

    for (auto& n : manualUi.manuals) {
        if (ImGui::Button(n.second.c_str())) {
            manualUi.manualName.append(n.second);

            std::string filename = std::to_string(n.first);
            filename.push_back('_');
            filename.append(n.second);
            filename.append(".man");

            LoadManualFile(manualUi, filename, hotkeys);
            ImGui::End();
            return;
        }
    }

    ImGui::End();
}

static bool RenderManualReturn(ManualUi& manualUi, ImVec2& size,
                               ImVec2& windowPos) {
    BeginStaticWindow("##manual-return", ImVec2(size.x, 0), windowPos);

    bool r = ImGui::Button("Return");

    ImVec2 s = ImGui::GetWindowSize();
    ImGui::End();

    size.y -= s.y;
    windowPos.y += s.y;

    return r;
}

void DrawManualScreen(App& app) {
    ContentArea a = DrawSidebar(app);

    if (app.manualUi.manuals.size() == 0) {
        LoadManualNames(app.manualUi);
    }

    ImVec2 windowSize = ImGui::GetIO().DisplaySize;
    ImVec2 size = ImVec2(a.width, windowSize.y);

    RenderHeader(app, app.manualUi, size, a.origin);

    if (app.manualUi.manualName.empty()) {
        RenderManualSelector(app.manualUi, app.editorUi.shortcuts, size,
                             a.origin);
    } else {
        if (RenderManualReturn(app.manualUi, size, a.origin)) {
            app.manualUi.Clear();
            return;
        }

        bool searchBind = ImGui::IsKeyChordPressed(ImGuiKey_F | ImGuiMod_Ctrl);

        app.manualUi.shouldFocusSearch = searchBind;
        RenderSearchBar(app.manualUi, size, a.origin);

        // hacky solution so I can also draw the manual in a new page.
        BeginStaticWindow("##manual-page", size, a.origin);
        RenderManualPage(app.manualUi, app.fonts, size, a.origin);
    }
}

bool DrawIntroManual(App& app, ManualUi& introUi) {
    bool draw = true;

    if (introUi.manualName.empty()) {
        LoadManualFile(introUi, "1_Introduction.man", app.editorUi.shortcuts);
        introUi.manualName.append("Introduction.man");
    }

    // Opens expanded in the middle, whatever imgui.ini remembers
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetWorkCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(
        ImVec2(viewport->WorkSize.x * 0.6f, viewport->WorkSize.y * 0.75f),
        ImGuiCond_Appearing);
    ImGui::SetNextWindowCollapsed(false, ImGuiCond_Appearing);
    ImGui::Begin("Introduction", &draw);

    ImVec2 s = ImGui::GetWindowSize();
    bool changed = false;

    if (s.x < 100) {
        s.x = 100;
        changed = true;
    }

    if (s.y < 100) {
        s.y = 100;
        changed = true;
    }

    if (changed && !ImGui::IsWindowCollapsed()) {
        ImGui::SetWindowSize(s);
    }

    ImVec2 p = ImGui::GetWindowPos();
    p.y += ImGui::GetFrameHeight();
    s.y -= ImGui::GetFrameHeight();

    // Render manual page automatically ends the begin
    RenderManualPage(introUi, app.fonts, s, p);

    return draw;
}
