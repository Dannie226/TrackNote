#pragma once

#include <cstdint>
#include <string>
#include <vector>

/*
 * A run of text with one style
 */
struct Span {
    std::string text;
    bool bold = false;
    bool italic = false;
    bool code = false;
    bool strike = false;
};

enum class BlockKind : uint8_t {
    Paragraph,
    Heading,
    Bullet,
    Numbered,
    Quote,
    Code,
    Rule
};

/*
 * One line or paragraph of a text box. Level is 1 to 6 for headings
 * and the item's number for numbered lists. Code blocks keep their
 * lines as written in one span
 */
struct Block {
    BlockKind kind = BlockKind::Paragraph;
    int level = 0;
    std::vector<Span> spans;
};

/*
 * Headings (#), bullets (-, *, +), numbered items (1.), quotes (>),
 * fenced code (```), rules (---) and paragraphs. Lines of a paragraph
 * are joined with a space and a blank line ends it
 */
std::vector<Block> ParseMarkdown(const std::string& text);

/*
 * **bold**, *italic*, `code`, ~~strike~~, and __ and _ like ** and *.
 * A marker with nothing to close it stays as text, and \ makes the
 * next character plain text
 */
std::vector<Span> ParseInline(const std::string& text);
