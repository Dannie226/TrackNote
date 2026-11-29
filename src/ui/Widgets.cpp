#include "./Widgets.hpp"

#include "./Icons.hpp"

#include <cfloat>
#include <cmath>
#include <ctime>
#include <functional>

namespace ui {

// Sizes follow the UI scale, like ImGui's own text
static float SizeOf(ImFont* font) {
    return font->LegacySize * ImGui::GetStyle().FontScaleMain;
}

void DrawText(ImDrawList* draw, ImFont* font, ImVec2 pos, ImU32 color,
              const char* text, float wrapWidth) {
    draw->AddText(font, SizeOf(font), pos, color, text, nullptr, wrapWidth);
}

ImVec2 Measure(ImFont* font, const char* text) {
    return font->CalcTextSizeA(SizeOf(font), FLT_MAX, 0, text);
}

std::string Ellipsize(ImFont* font, const std::string& text, float maxWidth) {
    if (Measure(font, text.c_str()).x <= maxWidth) {
        return text;
    }
    std::string cut = text;
    while (!cut.empty() && Measure(font, (cut + "...").c_str()).x > maxWidth) {
        cut.pop_back();
    }
    return cut + "...";
}

void Tooltip(const char* text) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort |
                             ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", text);
    }
}

void BeginCard(const Fonts& fonts, const char* id, const char* title,
               const char* subtitle, float width) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, Palette::CardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24, 20));
    ImGui::BeginChild(id, ImVec2(width, 0),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                          ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PushFont(fonts.cardTitle, fonts.cardTitle->LegacySize);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::TextMuted);
    ImGui::TextWrapped("%s", subtitle);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 4));
}

void EndCard() {
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    ImGui::Dummy(ImVec2(0, 16));
}

bool BeginTile(const char* id, ImVec2 size) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool hovered =
        ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
        ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + size.x, pos.y + size.y));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border,
                          hovered ? Palette::Accent : Palette::CardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 10));
    // The theme turns child borders off, and a tile needs its outline
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1);
    // The wheel scrolls whatever the tiles are in
    ImGui::BeginChild(id, size,
                      ImGuiChildFlags_Borders |
                          ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar |
                          ImGuiWindowFlags_NoScrollWithMouse);
    return hovered;
}

bool EndTile() {
    bool clicked = ImGui::IsWindowHovered() &&
                   ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                   !ImGui::IsAnyItemHovered();
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
    return clicked;
}

void ToolbarLabel(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::BarText);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
}

bool IconButton(const char* id, ImFont* font, const char* icon, ImVec2 size,
                bool selected, const char* tooltip, ImU32 color) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, size);
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 end(pos.x + size.x, pos.y + size.y);

    if (selected) {
        draw->AddRectFilled(ImVec2(pos.x, pos.y + 1), ImVec2(end.x, end.y + 1),
                            Palette::Shadow, 6);
        draw->AddRectFilled(pos, end, Palette::CardBg, 6);
    } else if (hovered) {
        draw->AddRectFilled(pos, end, Palette::Rgb(0xFFFFFF, 70), 6);
    }

    ImVec2 glyph = Measure(font, icon);
    DrawText(
        draw, font,
        ImVec2(pos.x + (size.x - glyph.x) / 2, pos.y + (size.y - glyph.y) / 2),
        selected ? Palette::Accent : color, icon);
    if (tooltip) {
        Tooltip(tooltip);
    }
    return clicked;
}

bool Chip(const char* id, ImFont* font, const char* label, bool selected,
          bool star) {
    ImVec2 text = Measure(font, label);
    float iconWidth = star ? 16 : 0;
    ImVec2 size(text.x + 20 + iconWidth, 26);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, size);
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 end(pos.x + size.x, pos.y + size.y);

    ImU32 background = selected  ? Palette::AccentSoft
                       : hovered ? Palette::CardBg
                                 : Palette::ChipBg;
    draw->AddRectFilled(pos, end, background, 6);
    draw->AddRect(pos, end, selected ? Palette::Accent : Palette::ChipBorder, 6,
                  0, selected ? 1.5f : 1.0f);
    if (star) {
        Star(draw, ImVec2(pos.x + 16, pos.y + size.y / 2), 5.5f, true,
             Palette::TextFaint);
    }
    DrawText(draw, font,
             ImVec2(pos.x + 10 + iconWidth, pos.y + (size.y - text.y) / 2),
             selected ? Palette::Accent : Palette::Text, label);
    return clicked;
}

bool Button(const char* id, const Fonts& fonts, const char* icon,
            const char* label, bool primary, float height) {
    ImFont* font = fonts.medium;
    std::string text = *icon ? std::string(icon) + "  " + label : label;
    ImVec2 textSize = Measure(font, text.c_str());
    ImVec2 size(textSize.x + 36, height);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, size);
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 end(pos.x + size.x, pos.y + size.y);

    if (primary) {
        draw->AddRectFilled(
            pos, end, hovered ? Palette::AccentHover : Palette::Accent, 8);
    } else {
        draw->AddRectFilled(pos, end,
                            hovered ? Palette::ContentBg : Palette::CardBg, 8);
        draw->AddRect(pos, end, Palette::CardBorder, 8);
    }
    DrawText(draw, font, ImVec2(pos.x + 18, pos.y + (size.y - textSize.y) / 2),
             primary ? Palette::White : Palette::Text, text.c_str());
    return clicked;
}

bool SearchBox(const char* id, const Fonts& fonts, char* buffer,
               size_t bufferSize, float width, const char* hint) {
    constexpr float kHeight = 36;
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + kHeight),
                        Palette::PreviewBg, 6);
    DrawText(draw, fonts.body, ImVec2(pos.x + 12, pos.y + 9),
             Palette::TextMuted, Icon::Search);

    // Borderless input placed after the icon
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 10));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + 32, pos.y));
    ImGui::SetNextItemWidth(width - 40);
    bool changed = ImGui::InputTextWithHint(id, hint, buffer, bufferSize);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
    return changed;
}

float Badge(ImDrawList* draw, ImFont* font, ImVec2 pos, const char* text,
            ImU32 background, ImU32 color) {
    ImVec2 size = Measure(font, text);
    float width = size.x + 12;
    draw->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + 16), background, 4);
    DrawText(draw, font, ImVec2(pos.x + 6, pos.y + (16 - size.y) / 2), color,
             text);
    return width;
}

void Avatar(ImDrawList* draw, ImFont* font, ImVec2 center, float radius,
            const std::string& id, const std::string& name) {
    static const ImU32 kColors[] = {
        Palette::Rgb(0x8B5E3C), Palette::Rgb(0x4B6584), Palette::Rgb(0x6A4C93),
        Palette::Rgb(0x2D6A4F)};

    std::string initials;
    for (size_t i = 0; i < name.size() && initials.size() < 2; i++) {
        if (name[i] != ' ' && (i == 0 || name[i - 1] == ' ')) {
            initials += name[i];
        }
    }

    draw->AddCircleFilled(center, radius,
                          kColors[std::hash<std::string>{}(id) % 4]);
    draw->AddCircle(center, radius, Palette::White, 0, 1.5f);
    ImVec2 size = Measure(font, initials.c_str());
    DrawText(draw, font, ImVec2(center.x - size.x / 2, center.y - size.y / 2),
             Palette::White, initials.c_str());
}

void Star(ImDrawList* draw, ImVec2 center, float radius, bool filled,
          ImU32 color) {
    constexpr float kPi = 3.14159265f;
    // Ten points alternating between the outer and inner radius
    ImVec2 points[10];
    for (int i = 0; i < 10; i++) {
        float r = i % 2 == 1 ? radius * 0.45f : radius;
        float angle = -kPi / 2 + i * kPi / 5;
        points[i] = ImVec2(center.x + std::cos(angle) * r,
                           center.y + std::sin(angle) * r);
    }
    // A star isn't convex, so it's filled as a fan from the center
    for (int i = 0; filled && i < 10; i++) {
        draw->AddTriangleFilled(center, points[i], points[(i + 1) % 10], color);
    }
    draw->AddPolyline(points, 10, color, ImDrawFlags_Closed, 1.5f);
}

std::string RelativeDate(int64_t time, int64_t now) {
    std::time_t t = time;
    std::time_t n = now;
    std::tm a = *std::localtime(&t);
    std::tm b = *std::localtime(&n);

    if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday) {
        return "Today";
    }
    if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday - 1) {
        return "Yesterday";
    }
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%b %d", &a);
    return buffer;
}

bool AccentPicker(const char* id, ImU32& accent) {
    constexpr float kRadius = 13.0f;
    bool changed = false;
    ImGui::PushID(id);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    for (ImU32 color : kAccents) {
        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::PushID(static_cast<int>(color));
        if (ImGui::InvisibleButton("##accent",
                                   ImVec2(kRadius * 2, kRadius * 2))) {
            accent = color;
            changed = true;
        }
        ImGui::PopID();
        ImVec2 center(pos.x + kRadius, pos.y + kRadius);
        draw->AddCircleFilled(center, kRadius - 4, color);
        if (accent == color) {
            draw->AddCircle(center, kRadius - 1, color, 0, 2.0f);
        }
        ImGui::SameLine();
    }
    ImVec4 custom = ImGui::ColorConvertU32ToFloat4(accent);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         (kRadius * 2 - ImGui::GetFrameHeight()) / 2);
    if (ImGui::ColorEdit3("##custom", &custom.x,
                          ImGuiColorEditFlags_NoInputs |
                              ImGuiColorEditFlags_NoLabel |
                              ImGuiColorEditFlags_NoTooltip)) {
        accent = ImGui::ColorConvertFloat4ToU32(custom);
        changed = true;
    }
    Tooltip("Any other color");
    ImGui::PopID();
    return changed;
}

} // namespace ui
