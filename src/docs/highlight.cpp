#include "./highlight.hpp"
#include "imgui.h"
#include "imgui_internal.h"

TextHighlighter::TextHighlighter() {}

bool TextHighlighter::InfoNeedsUpdate() {
    ImVec2 pos = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();

    if (pos.x != windowPos.x || pos.y != windowPos.y ||
        size.x != windowSize.x || size.y != windowSize.y) {
        return false;
    }

    windowPos = pos;
    windowSize = size;
    glyphInfo.clear();

    return true;
}

void TextHighlighter::AddHighlightInfo(const std::string& s, float wrapWidth) {
    if (wrapWidth == 0.0) {
        wrapWidth = ImGui::GetContentRegionAvail().x;
    }

    ImFont* font = ImGui::GetFont();
    float fontSize = ImGui::GetFontSize();
    ImFontBaked* baked = font->GetFontBaked(fontSize);

    float lineHeight = ImGui::GetTextLineHeight();
    ImVec2 cursorPos = ImGui::GetCursorScreenPos();

    const char* end = s.data() + s.length();
    size_t head = 0;

    while (head < s.length()) {
        const char* lineStart = s.data() + head;
        const char* lineEnd =
            font->CalcWordWrapPosition(fontSize, lineStart, end, wrapWidth);

        size_t len = lineEnd - lineStart;

        if (len == 0) {
            len++;
        }

        ImVec2 glyphPos = cursorPos;

        for (size_t i = 0; i < len; i++) {
            float w = baked->GetCharAdvance(*(lineStart + i));

            glyphInfo.push_back(
                GlyphInfo{len - i, glyphPos, ImVec2(w, lineHeight)});

            glyphPos.x += w;
        }

        cursorPos.y += lineHeight;
        head += len;

        while (head < s.length() && (s[head] == ' ' || s[head] == '\n')) {
            head++;
        }
    }
}

// Draws a box around the indices
// Does handle multiline boxes
// This is intended to be used in combination with the
// substring search (i.e. thats why the length around
// all the indices is the same)
void TextHighlighter::HighlightText(std::vector<size_t> indices,
                                    size_t length) {
    // Just don't highlight anything ig
    if (length == 0) {
        return;
    }

    ImDrawList* drawList = ImGui::GetWindowDrawList();

    for (auto i : indices) {
        size_t boxLen = length;

        while (boxLen > 0) {
            if (i >= glyphInfo.size()) {
                break;
            }

            GlyphInfo info = glyphInfo[i];
            size_t len = info.remLength < boxLen ? info.remLength : boxLen;

            ImVec2 highlightMin = info.pos;

            ImVec2 highlightMax = info.pos;
            highlightMax.x += info.size.x;
            highlightMax.y += info.size.y;

            for (size_t j = 1; j < len; j++) {
                GlyphInfo info = glyphInfo[i + j];

                highlightMax.x += info.size.x;
            }

            drawList->AddRectFilled(highlightMin, highlightMax,
                                    ImColor(255, 255, 128));

            boxLen -= len;
            i += len;
        }
    }
}

// Sets the window scroll to look at the given index
// Again, intended to be used in combination with the
// substring search
void TextHighlighter::ScrollToIndex(size_t index) {
    if (index >= glyphInfo.size()) {
        return;
    }

    ImRect r;

    GlyphInfo i = glyphInfo[index];

    // Just box the first character and
    // scroll to it. It isn't perfect,
    // but should be more than good enough
    r.Min = i.pos;
    r.Max = i.pos;
    r.Max.x += i.pos.x;
    r.Max.y += i.pos.y;

    // Scroll to move the glyph to the center of the window
    // Should be fine... probably...
    ImGui::ScrollToRect(ImGui::GetCurrentWindow(), r,
                        ImGuiScrollFlags_AlwaysCenterY);
}
