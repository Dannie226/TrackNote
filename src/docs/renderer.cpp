#include "renderer.hpp"
#include "docs/suffix.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "ui/Shortcuts.hpp"
#include "ui/Theme.hpp"
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <utility>

// class ManualRenderer {
// public:
//     void LoadManualFile(const std::string& filename,
//                         abstrack::HotkeyEditor& hotkeys);
//     void Render();
//     void UnloadManualFile();
//
// private:
//     std::vector<LineEntry> lines;
//     std::string text;
//     std::vector<size_t> suffixArray;
//     TextHighlighter highlighter;
// };

void ManualRenderer::LoadManualFile(const std::string& filename,
                                    const abstrack::HotkeyEditor& hotkeys) {
    std::ifstream manualFile(TRACKNOTE_ASSETS "/" + filename);

    if (!manualFile.is_open()) {
        return;
    }

    LineType type;
    std::string line;

    std::vector<std::pair<LineType, size_t>> viewIndices;
    size_t startIndex = 0;

    size_t lineNum = 0;

    // Read full file and do some line parsing for line
    // type (header vs. normal text) + an extra for hotkeys
    while (std::getline(manualFile, line)) {
        lineNum++;

        if (line.size() == 0) {
            if (startIndex == text.size()) {
                continue;
            }

            viewIndices.emplace_back(type, startIndex);
            startIndex = text.size();

            continue;
        }

        if (line.find("### ") == 0) {
            type = Header3;
        } else if (line.find("## ") == 0) {
            type = Header2;
        } else if (line.find("# ") == 0) {
            type = Header1;
        } else {
            type = NormalText;
        }

        size_t lineOffset = 0;
        size_t subIndex = 0;

        // Surround keybind substitutions with $

        while (subIndex = line.find('$', lineOffset),
               subIndex != std::string::npos) {
            // Append text up to keybind
            text.append(line.begin() + lineOffset, line.begin() + subIndex);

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
            } else if (name == "trackpad_area") {
                shortcutId = ShortcutId::kShortcutTrackpadArea;
            } else if (name == "text") {
                shortcutId = ShortcutId::kShortcutText;
            } else if (name == "prev_page") {
                shortcutId = ShortcutId::kShortcutPreviousPage;
            } else if (name == "next_page") {
                shortcutId = ShortcutId::kShortcutNextPage;
            } else {
                std::string e;
                e += "Unknown shortcut name: ";
                e += name;

                throw std::runtime_error(e);
            }

            // Get keybind chord
            std::string keyChord = ShortcutName(hotkeys, shortcutId);

            // append keybind
            text.append(line);

            // Go past the ending $ and continue looking
            keyEndIndex++;
            lineOffset = keyEndIndex;
        }

        // No more things to parse for the line, append the rest
        text.append(line.begin() + lineOffset, line.end());
    }

    for (size_t i = 0; i < viewIndices.size(); i++) {
        auto v = viewIndices[i];
        size_t start = v.second;
        size_t end;

        if (i == viewIndices.size() - 1) {
            end = text.size();
        } else {
            end = viewIndices[i + 1].second;
        }

        lines.push_back(LineEntry{
            v.first, std::string_view(text.data() + start, end - start)});
    }

    ComputeSuffixArray(text, suffixArray);
}

void ManualRenderer::Render(Fonts& fonts) {
    char buf[64];
    ImGui::InputText("#manualSearch", buf, IM_COUNTOF(buf));

    bool needsUpdate = highlighter.InfoNeedsUpdate();

    for (auto& l : lines) {
        float setSize;

        // Push font for whatever type it is
        switch (l.type) {
        case Header1:
            ImGui::PushFont(fonts.heading, 28);
            break;

        case Header2:
            ImGui::PushFont(fonts.heading, 24);
            break;

        case Header3:
            ImGui::PushFont(fonts.body, 20);
            break;

        case NormalText:
            ImGui::PushFont(fonts.body, 18);
            break;
        }

        if (needsUpdate) {
            highlighter.AddHighlightInfo(l.line);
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

    std::string_view search{buf};

    if (search.size() > 0) {
        FindSubstring(search, text, suffixArray, searchIndices);

        highlighter.HighlightText(searchIndices, search.size());
    }
}

void ManualRenderer::UnloadManualFile() {
    lines.clear();
    text.clear();
    suffixArray.clear();
    highlighter.Clear();
}
