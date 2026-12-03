#include "ui/MarkdownView.hpp"

#include "markdown/Markdown.hpp"

#include <algorithm>
#include <cfloat>
#include <string>
#include <vector>

constexpr float kLineSpacing = 1.25f; // line height over font size
constexpr float kSlant = 0.2f;        // italic lean, in x per unit of y

static float HeadingScale(int level) {
    static const float kScales[] = {1.6f, 1.4f, 1.2f, 1.1f, 1.0f, 1.0f};
    return kScales[std::clamp(level, 1, 6) - 1];
}

// There's no italic font, so the glyphs added since vertex first are
// leaned about the baseline instead
static void Slant(ImDrawList* draw, int first, float baseline) {
    for (int i = first; i < draw->VtxBuffer.Size; i++) {
        ImDrawVert& v = draw->VtxBuffer[i];
        v.pos.x += (baseline - v.pos.y) * kSlant;
    }
}

// Where the next word of a block goes. Words wrap back to left
struct Pen {
    ImDrawList* draw;
    float left;
    float right;
    float x;
    float y;
    float size;
    ImU32 color;
    float widest; // the right end of the widest line so far
};

static float LineHeight(const Pen& pen) { return pen.size * kLineSpacing; }

// Word by word, so styles can change mid line. A word starts a new line
// when it doesn't fit, but its trailing spaces may hang past the edge
static void PutSpan(Pen& pen, const Fonts& fonts, const Span& span, bool bold) {
    ImFont* font = span.bold || bold ? fonts.heading : fonts.body;
    const std::string& text = span.text;
    size_t start = 0;
    while (start < text.size()) {
        size_t space = std::min(text.find(' ', start), text.size());
        size_t end = std::min(text.find_first_not_of(' ', space), text.size());
        const char* begin = text.c_str() + start;
        float word = font->CalcTextSizeA(pen.size, FLT_MAX, 0, begin,
                                         text.c_str() + space)
                         .x;
        float advance =
            font->CalcTextSizeA(pen.size, FLT_MAX, 0, begin, text.c_str() + end)
                .x;
        if (pen.x > pen.left && pen.x + word > pen.right) {
            pen.x = pen.left;
            pen.y += LineHeight(pen);
        }
        if (pen.draw) {
            ImVec2 at(pen.x, pen.y);
            if (span.code) {
                pen.draw->AddRectFilled(
                    ImVec2(at.x - 2, at.y),
                    ImVec2(at.x + word + 2, at.y + LineHeight(pen)),
                    Palette::ChipBg, 3);
            }
            int first = pen.draw->VtxBuffer.Size;
            pen.draw->AddText(font, pen.size, at, pen.color, begin,
                              text.c_str() + space);
            if (span.italic) {
                Slant(pen.draw, first, at.y + pen.size * 0.8f);
            }
            if (span.strike) {
                float mid = at.y + pen.size * 0.6f;
                pen.draw->AddLine(ImVec2(at.x, mid), ImVec2(at.x + word, mid),
                                  pen.color, std::max(1.0f, pen.size / 14));
            }
        }
        pen.widest = std::max(pen.widest, pen.x + word);
        pen.x += advance;
        start = end;
    }
}

// Fenced code keeps its lines as written, on a tinted background
static ImVec2 DrawCodeBlock(ImDrawList* draw, const Fonts& fonts, ImVec2 pos,
                            float width, float size, const std::string& code) {
    float pad = size * 0.3f;
    int lines =
        static_cast<int>(std::count(code.begin(), code.end(), '\n')) + 1;
    float height = lines * size * kLineSpacing + pad * 2;
    float longest = fonts.body->CalcTextSizeA(size, FLT_MAX, 0, code.c_str()).x;
    if (draw) {
        draw->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + height),
                            Palette::ChipBg, 4);
        size_t start = 0;
        for (int i = 0; i < lines; i++) {
            size_t end = std::min(code.find('\n', start), code.size());
            float y = pos.y + pad + i * size * kLineSpacing;
            draw->AddText(fonts.body, size, ImVec2(pos.x + pad, y),
                          Palette::Text, code.c_str() + start,
                          code.c_str() + end);
            start = end + 1;
        }
    }
    return ImVec2(longest + pad * 2, height);
}

ImVec2 DrawMarkdown(ImDrawList* draw, const Fonts& fonts, ImVec2 pos,
                    float width, float size, const std::string& text) {
    // A canvas squeezed to no width has no scale, and ImGui can't make a
    // font that small
    if (!(size > 0)) {
        return ImVec2(0, 0);
    }
    float y = pos.y;
    float widest = 0;
    std::vector<Block> blocks = ParseMarkdown(text);
    for (size_t i = 0; i < blocks.size(); i++) {
        const Block& block = blocks[i];
        if (i > 0) {
            y += size * 0.35f;
        }
        if (block.kind == BlockKind::Rule) {
            if (draw) {
                draw->AddLine(ImVec2(pos.x, y + size / 2),
                              ImVec2(pos.x + width, y + size / 2),
                              Palette::ChipBorder, std::max(1.0f, size / 14));
            }
            y += size;
            continue;
        }
        if (block.kind == BlockKind::Code) {
            std::string code = block.spans.empty() ? "" : block.spans[0].text;
            ImVec2 block =
                DrawCodeBlock(draw, fonts, ImVec2(pos.x, y), width, size, code);
            widest = std::max(widest, block.x);
            y += block.y;
            continue;
        }

        bool heading = block.kind == BlockKind::Heading;
        float s = heading ? size * HeadingScale(block.level) : size;
        bool quote = block.kind == BlockKind::Quote;
        float indent = 0;
        if (block.kind == BlockKind::Bullet) {
            indent = s * 1.2f;
            if (draw) {
                draw->AddCircleFilled(ImVec2(pos.x + s * 0.45f, y + s * 0.65f),
                                      s * 0.15f, Palette::Text);
            }
        } else if (block.kind == BlockKind::Numbered) {
            std::string number = std::to_string(block.level) + ".";
            indent = std::max(
                s * 1.2f,
                fonts.body->CalcTextSizeA(s, FLT_MAX, 0, number.c_str()).x +
                    s * 0.4f);
            if (draw) {
                draw->AddText(fonts.body, s, ImVec2(pos.x, y), Palette::Text,
                              number.c_str());
            }
        } else if (quote) {
            indent = s * 0.9f;
        }

        Pen pen{draw,
                pos.x + indent,
                pos.x + width,
                pos.x + indent,
                y,
                s,
                quote ? Palette::TextMuted : Palette::Text,
                pos.x};
        for (const Span& span : block.spans) {
            PutSpan(pen, fonts, span, heading);
        }
        widest = std::max(widest, pen.widest - pos.x);
        float bottom = pen.y + LineHeight(pen);
        if (quote && draw) {
            draw->AddRectFilled(ImVec2(pos.x, y),
                                ImVec2(pos.x + s * 0.2f, bottom),
                                Palette::ChipBorder, 2);
        }
        y = bottom;
    }
    // An empty box still takes a line, so it can be clicked
    return ImVec2(widest, std::max(y - pos.y, size));
}
