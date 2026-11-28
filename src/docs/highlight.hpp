#pragma once

#include <cstddef>
#include <imgui.h>
#include <string_view>
#include <vector>

struct GlyphInfo {

    // Number of characters until the end
    // of the line.
    // Includes the current character
    size_t remLength;

    // Position of the glyph in the window
    ImVec2 pos;

    // Size of the glyph on the screen
    ImVec2 size;
};

class TextHighlighter {
public:
    TextHighlighter();

    // Tells whether or not the internal text information
    // needs updated
    // This should be called at the start of every frame that
    // the text needing to be highlighted is rendered.
    // If true is returned, all the internal highlight info
    // has been cleared because the information needs update.
    bool InfoNeedsUpdate();

    // Adds the highlight info to the internal data
    // Only call this if InfoNeedsUpdate returns true
    // Also, call this directly before rendering the
    // text with ImGui::TextWrapped
    // This function assumes that all calls to it
    // are on new ImGui lines. (i.e. Don't call
    // ImGui::SameLine) for the lines you wish to
    // highlight.
    // If wrapWidth == 0.0, then the windows full content
    // region is used as the width
    // Otherwise, make sure to set the wrap position alongside
    // this function
    void AddHighlightInfo(std::string_view s, float wrapWidth = 0.0);

    // Draws a box around the indices
    // Does handle multiline boxes
    // This is intended to be used in combination with the
    // substring search (i.e. thats why the length around
    // all the indices is the same)
    void HighlightText(std::vector<size_t> indices, size_t length,
                       size_t selected);

    // Sets the window scroll to look at the given index
    // Again, intended to be used in combination with the
    // substring search
    void ScrollToIndex(size_t index);

    // Clears the internal state of the highlighter
    void Clear();

private:
    float windowWidth;
    std::vector<GlyphInfo> glyphInfo;
};
