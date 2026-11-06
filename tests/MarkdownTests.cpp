#include "markdown/Markdown.hpp"

#include "Check.hpp"

static bool IsSpan(const Span& span, const std::string& text, bool bold,
                   bool italic, bool code = false) {
    return span.text == text && span.bold == bold && span.italic == italic &&
           span.code == code;
}

static void TestInlineStyles() {
    std::vector<Span> spans = ParseInline("a **b** *c* `d*e`");
    CHECK(spans.size() == 6);
    CHECK(IsSpan(spans[0], "a ", false, false));
    CHECK(IsSpan(spans[1], "b", true, false));
    CHECK(IsSpan(spans[3], "c", false, true));
    CHECK(IsSpan(spans[5], "d*e", false, false, true));

    spans = ParseInline("***both*** __b__ _i_ ~~gone~~");
    CHECK(IsSpan(spans[0], "both", true, true));
    CHECK(IsSpan(spans[2], "b", true, false));
    CHECK(IsSpan(spans[4], "i", false, true));
    CHECK(spans[6].text == "gone" && spans[6].strike);

    spans = ParseInline("**bold *and italic***");
    CHECK(IsSpan(spans[0], "bold ", true, false));
    CHECK(IsSpan(spans[1], "and italic", true, true));
}

static void TestLiteralMarkers() {
    // Nothing to close them, inside a word, around spaces, or escaped
    std::vector<Span> spans = ParseInline("2 * 3 = 6, **open, snake_case_name");
    CHECK(spans.size() == 1);
    CHECK(spans[0].text == "2 * 3 = 6, **open, snake_case_name");

    spans = ParseInline("\\*not italic\\*");
    CHECK(spans.size() == 1 && spans[0].text == "*not italic*");
    CHECK(!spans[0].italic);

    CHECK(ParseInline("").empty());
}

static void TestBlocks() {
    std::vector<Block> blocks = ParseMarkdown("# Title\n"
                                              "## Sub ##\n"
                                              "- one\n"
                                              "* two\n"
                                              "3. three\n"
                                              "> quoted\n"
                                              "---\n"
                                              "####### not a heading");
    CHECK(blocks.size() == 8);
    CHECK(blocks[0].kind == BlockKind::Heading && blocks[0].level == 1);
    CHECK(blocks[0].spans[0].text == "Title");
    CHECK(blocks[1].kind == BlockKind::Heading && blocks[1].level == 2);
    CHECK(blocks[1].spans[0].text == "Sub ##");
    CHECK(blocks[2].kind == BlockKind::Bullet);
    CHECK(blocks[3].kind == BlockKind::Bullet);
    CHECK(blocks[4].kind == BlockKind::Numbered && blocks[4].level == 3);
    CHECK(blocks[5].kind == BlockKind::Quote);
    CHECK(blocks[5].spans[0].text == "quoted");
    CHECK(blocks[6].kind == BlockKind::Rule);
    CHECK(blocks[7].kind == BlockKind::Paragraph);
}

static void TestParagraphs() {
    std::vector<Block> blocks =
        ParseMarkdown("first line\nsecond *line*\n\n\nnew paragraph\r\n");
    CHECK(blocks.size() == 2);
    CHECK(blocks[0].spans[0].text == "first line second ");
    CHECK(blocks[0].spans[1].text == "line" && blocks[0].spans[1].italic);
    CHECK(blocks[1].spans[0].text == "new paragraph");

    CHECK(ParseMarkdown("").empty());
    CHECK(ParseMarkdown("\n  \n").empty());
}

static void TestCodeBlocks() {
    std::vector<Block> blocks =
        ParseMarkdown("```cpp\nint x = 2 * 3;\n  # kept\n```\nafter");
    CHECK(blocks.size() == 2);
    CHECK(blocks[0].kind == BlockKind::Code);
    CHECK(blocks[0].spans[0].text == "int x = 2 * 3;\n  # kept");
    CHECK(blocks[0].spans[0].code);
    CHECK(blocks[1].kind == BlockKind::Paragraph);

    // An unclosed fence runs to the end
    blocks = ParseMarkdown("```\n**raw**");
    CHECK(blocks.size() == 1 && blocks[0].spans[0].text == "**raw**");
}

int main() {
    TestInlineStyles();
    TestLiteralMarkers();
    TestBlocks();
    TestParagraphs();
    TestCodeBlocks();
    return CheckResult("MarkdownTests");
}
