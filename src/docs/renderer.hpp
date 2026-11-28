#pragma once
#include "docs/highlight.hpp"

#include "abstrack/ui/HotkeyEditor.hpp"
#include "ui/Theme.hpp"

#include <string>
#include <string_view>
#include <vector>

enum LineType { Header1, Header2, Header3, NormalText };

struct LineEntry {
    LineType type;
    std::string_view line;
};

class ManualRenderer {
public:
    void LoadManualFile(const std::string& filename,
                        const abstrack::HotkeyEditor& hotkeys);
    void Render(Fonts& fonts);
    void UnloadManualFile();

private:
    std::vector<LineEntry> lines;
    std::string text;
    std::vector<size_t> suffixArray;
    std::vector<size_t> searchIndices;
    TextHighlighter highlighter;
};
