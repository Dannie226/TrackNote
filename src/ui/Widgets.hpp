#pragma once

#include "./Theme.hpp"

#include <cstdint>
#include <string>

/*
 * Small widgets drawn to match the mockups. Each one places itself at
 * the current ImGui cursor
 */
namespace ui {

void DrawText(ImDrawList* draw, ImFont* font, ImVec2 pos, ImU32 color,
              const char* text, float wrapWidth = 0);
ImVec2 Measure(ImFont* font, const char* text);

/*
 * Cuts text to fit maxWidth, ending with "..."
 */
std::string Ellipsize(ImFont* font, const std::string& text, float maxWidth);

void Tooltip(const char* text);

// White text, so labels stand out on the toolbar band
void ToolbarLabel(const char* text);

// Square button with one icon. Returns true when clicked
bool IconButton(const char* id, ImFont* font, const char* icon, ImVec2 size,
                bool selected = false, const char* tooltip = nullptr,
                ImU32 color = Palette::Text);

// Rounded filter pill. Selected chips get the accent outline
bool Chip(const char* id, ImFont* font, const char* label, bool selected,
          bool star = false);

/*
 * A rounded card with a title and a muted line under it, as wide as
 * width and as tall as what's drawn in it. Every BeginCard needs an
 * EndCard, which also leaves a gap before the next card
 */
void BeginCard(const Fonts& fonts, const char* id, const char* title,
               const char* subtitle, float width);
void EndCard();

/*
 * A card to click, like a note in the library, with ImGui laying out
 * what's in it. Returns true while hovered. Every BeginTile needs an
 * EndTile, which returns true when the tile was clicked anywhere but on
 * a button in it
 */
bool BeginTile(const char* id, ImVec2 size);
bool EndTile();

// Icon and label button, filled with the accent when primary
bool Button(const char* id, const Fonts& fonts, const char* icon,
            const char* label, bool primary, float height = 38);

// Search field with a magnifier icon. Returns true while the text changes
bool SearchBox(const char* id, const Fonts& fonts, char* buffer,
               size_t bufferSize, float width, const char* hint);

// Tiny label like LOCAL. Returns its width
float Badge(ImDrawList* draw, ImFont* font, ImVec2 pos, const char* text,
            ImU32 background, ImU32 color);

// Circle with initials. The color comes from the id, so each person
// keeps the same one
void Avatar(ImDrawList* draw, ImFont* font, ImVec2 center, float radius,
            const std::string& id, const std::string& name);

void Star(ImDrawList* draw, ImVec2 center, float radius, bool filled,
          ImU32 color);

// "Today", "Yesterday", or "Sep 24"
std::string RelativeDate(int64_t time, int64_t now);

/*
 * A round swatch per accent in kAccents, then ImGui's color picker for any
 * other. Returns true when accent changed
 */
bool AccentPicker(const char* id, ImU32& accent);

} // namespace ui
