#include "./highlight.hpp"
#include "imgui.h"
#include "imgui_internal.h"

TextHighlighter::TextHighlighter() {}

bool TextHighlighter::InfoNeedsUpdate() {
    ImVec2 size = ImGui::GetContentRegionAvail();

    // Because the wrapping only happens on the X
    // axis, that is the only parameter that matters.
    // The rest is handled by a bit of math to move
    // the boxes to the right screenspace location
    if (size.x != windowWidth) {
        windowWidth = size.x;
        glyphInfo.clear();
        return true;
    }

    return false;
}

void TextHighlighter::AddHighlightInfo(std::string_view s, float wrapWidth) {
    if (wrapWidth == 0.0) {
        wrapWidth = ImGui::GetContentRegionAvail().x;
    }

    ImFont* font = ImGui::GetFont();
    float fontSize = ImGui::GetFontSize();
    ImFontBaked* baked = font->GetFontBaked(fontSize);

    float lineHeight = ImGui::GetTextLineHeight();
    ImVec2 cursorPos = ImGui::GetCursorPos();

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
            glyphInfo.push_back(GlyphInfo{0, glyphPos, ImVec2(0, lineHeight)});
            head++;
        }
    }
}

// Draws a box around the indices
// Does handle multiline boxes
// This is intended to be used in combination with the
// substring search (i.e. thats why the length around
// all the indices is the same)
void TextHighlighter::HighlightText(std::vector<size_t> indices, size_t length,
                                    size_t selected) {
    // Just don't highlight anything ig
    if (length == 0) {
        return;
    }

    // Compute screenspace box offset
    ImVec2 boxOffset = ImGui::GetWindowPos();
    boxOffset.y -= ImGui::GetScrollY();

    ImDrawList* drawList = ImGui::GetWindowDrawList();

    size_t j = 0;

    for (auto i : indices) {
        size_t boxLen = length;

        while (boxLen > 0) {
            if (i >= glyphInfo.size()) {
                break;
            }

            GlyphInfo info = glyphInfo[i];
            size_t len = info.remLength < boxLen ? info.remLength : boxLen;

            // Spaces at the beginning of lines don't really
            // have a size... and also the remaining length is
            // 0
            if (len == 0) {
                i++;
                boxLen--;
                continue;
            }

            // Move box to the right screen position
            // Doing the math manually means that the highlight
            // info only needs to be reset on resize, not
            // move or scroll
            ImVec2 highlightMin = info.pos;
            highlightMin.x += boxOffset.x;
            highlightMin.y += boxOffset.y;

            ImVec2 highlightMax = highlightMin;
            highlightMax.x += info.size.x;
            highlightMax.y += info.size.y;

            for (size_t j = 1; j < len; j++) {
                GlyphInfo info = glyphInfo[i + j];

                highlightMax.x += info.size.x;
            }

            ImColor highlightColor = j == selected ? ImColor(128, 128, 0, 128)
                                                   : ImColor(255, 255, 0, 128);

            drawList->AddRectFilled(highlightMin, highlightMax, highlightColor);

            boxLen -= len;
            i += len;

            j++;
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

    GlyphInfo i = glyphInfo[index];

    i.pos.y -= i.size.y / 2;
    i.pos.y -= ImGui::GetWindowSize().y / 2;

    ImGui::SetScrollY(ImGui::GetCurrentWindow(), i.pos.y);

    // // Just box the first character and
    // // scroll to it. It isn't perfect,
    // // but should be good enough
    // r.Min = i.pos;
    // r.Min.x += boxOffset.x;
    // r.Min.y += boxOffset.y;
    //
    // r.Max = r.Min;
    // r.Max.x += i.pos.x;
    // r.Max.y += i.pos.y;
    //
    // // Scroll to move the glyph to the center of the window
    // // Should be fine... probably...
    // ImGui::ScrollToRect(ImGui::GetCurrentWindow(), r,
    //                     ImGuiScrollFlags_AlwaysCenterY);
}

void TextHighlighter::Clear() {
    glyphInfo.clear();
    windowWidth = 0;
}
