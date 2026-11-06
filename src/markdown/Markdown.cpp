#include "./Markdown.hpp"

#include <cctype>

// A piece of a line: plain text, a code span, or a run of *, _ or ~
// that may turn out to open or close a style
struct Token {
    std::string text;
    char mark = 0;
    bool code = false;
    bool open = false;
    bool close = false;
    int pair = -1; // the token it opens or closes, -1 if it's text
};

static bool IsWordChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c));
}

static std::vector<Token> Tokenize(const std::string& text) {
    std::vector<Token> tokens;
    auto addText = [&](const std::string& s) {
        if (tokens.empty() || tokens.back().mark || tokens.back().code) {
            tokens.push_back({});
        }
        tokens.back().text += s;
    };

    size_t i = 0;
    while (i < text.size()) {
        char c = text[i];
        if (c == '\\' && i + 1 < text.size() &&
            std::ispunct(static_cast<unsigned char>(text[i + 1]))) {
            addText(std::string(1, text[i + 1]));
            i += 2;
            continue;
        }
        if (c == '`') {
            size_t end = text.find('`', i + 1);
            if (end != std::string::npos) {
                Token code;
                code.text = text.substr(i + 1, end - i - 1);
                code.code = true;
                tokens.push_back(code);
                i = end + 1;
                continue;
            }
        }

        size_t run = i;
        while (run < text.size() && text[run] == c) {
            run++;
        }
        size_t length = run - i;
        bool marker = ((c == '*' || c == '_') && length <= 3) ||
                      (c == '~' && length == 2);
        if (!marker) {
            addText(text.substr(i, length));
            i = run;
            continue;
        }

        // A marker opens before a word and closes after one. Underscores
        // inside a word, like snake_case, are left alone
        char before = i > 0 ? text[i - 1] : ' ';
        char after = run < text.size() ? text[run] : ' ';
        bool spaceBefore = std::isspace(static_cast<unsigned char>(before));
        bool spaceAfter = std::isspace(static_cast<unsigned char>(after));
        Token token;
        token.mark = c;
        token.open = !spaceAfter && !(c == '_' && IsWordChar(before));
        token.close = !spaceBefore && !(c == '_' && IsWordChar(after));
        // *** is italic and bold, so it can close them one at a time
        if (length == 3) {
            token.text = std::string(1, c);
            tokens.push_back(token);
            length = 2;
        }
        token.text = std::string(length, c);
        tokens.push_back(token);
        i = run;
    }
    return tokens;
}

// Pairs each closing marker with the nearest open one of the same kind
static void PairMarkers(std::vector<Token>& tokens) {
    std::vector<int> openers;
    for (int i = 0; i < static_cast<int>(tokens.size()); i++) {
        Token& token = tokens[i];
        if (!token.mark) {
            continue;
        }
        if (token.close) {
            for (int k = static_cast<int>(openers.size()) - 1; k >= 0; k--) {
                Token& opener = tokens[openers[k]];
                if (opener.text == token.text) {
                    opener.pair = i;
                    token.pair = openers[k];
                    openers.erase(openers.begin() + k);
                    break;
                }
            }
        }
        if (token.pair < 0 && token.open) {
            openers.push_back(i);
        }
    }
}

std::vector<Span> ParseInline(const std::string& text) {
    std::vector<Token> tokens = Tokenize(text);
    PairMarkers(tokens);

    std::vector<Span> spans;
    Span style;
    auto add = [&](const std::string& s, bool code) {
        if (s.empty()) {
            return;
        }
        Span span = style;
        span.text = s;
        span.code = code;
        Span* last = spans.empty() ? nullptr : &spans.back();
        if (last && last->bold == span.bold && last->italic == span.italic &&
            last->code == span.code && last->strike == span.strike) {
            last->text += s;
        } else {
            spans.push_back(span);
        }
    };

    for (int i = 0; i < static_cast<int>(tokens.size()); i++) {
        const Token& token = tokens[i];
        if (!token.mark || token.pair < 0) {
            add(token.text, token.code);
            continue;
        }
        // Openers come before their pair, so they turn the style on
        bool on = token.pair > i;
        if (token.mark == '~') {
            style.strike = on;
        } else if (token.text.size() == 2) {
            style.bold = on;
        } else {
            style.italic = on;
        }
    }
    return spans;
}

static std::string TrimStart(const std::string& s) {
    size_t start = s.find_first_not_of(" \t");
    return start == std::string::npos ? "" : s.substr(start);
}

static std::string TrimEnd(const std::string& s) {
    size_t end = s.find_last_not_of(" \t");
    return end == std::string::npos ? "" : s.substr(0, end + 1);
}

// Three or more of -, * or _ and nothing else but spaces
static bool IsRule(const std::string& line) {
    if (line.empty() || (line[0] != '-' && line[0] != '*' && line[0] != '_')) {
        return false;
    }
    int count = 0;
    for (char c : line) {
        if (c == line[0]) {
            count++;
        } else if (c != ' ' && c != '\t') {
            return false;
        }
    }
    return count >= 3;
}

// The heading's level, or 0 if the line isn't one
static int HeadingLevel(const std::string& line) {
    size_t level = line.find_first_not_of('#');
    if (level == std::string::npos) {
        level = line.size();
    }
    bool spaced = level == line.size() || line[level] == ' ';
    return level >= 1 && level <= 6 && spaced ? static_cast<int>(level) : 0;
}

// The item's number and where its text starts, or -1 if it isn't one
static int ListNumber(const std::string& line, size_t& textStart) {
    size_t digits = 0;
    while (digits < line.size() && digits < 9 &&
           std::isdigit(static_cast<unsigned char>(line[digits]))) {
        digits++;
    }
    if (digits == 0 || digits + 1 >= line.size() ||
        (line[digits] != '.' && line[digits] != ')') ||
        line[digits + 1] != ' ') {
        return -1;
    }
    textStart = digits + 2;
    return std::stoi(line.substr(0, digits));
}

std::vector<Block> ParseMarkdown(const std::string& text) {
    std::vector<Block> blocks;
    // A paragraph or quote collects lines until it ends
    std::string pending;
    BlockKind pendingKind = BlockKind::Paragraph;
    auto flush = [&]() {
        if (!pending.empty()) {
            blocks.push_back({pendingKind, 0, ParseInline(pending)});
            pending.clear();
        }
    };
    auto addLine = [&](BlockKind kind, const std::string& line) {
        if (pendingKind != kind) {
            flush();
        }
        pendingKind = kind;
        pending += pending.empty() ? line : " " + line;
    };
    auto add = [&](BlockKind kind, int level, const std::string& line) {
        flush();
        blocks.push_back({kind, level, ParseInline(TrimStart(line))});
    };

    bool inCode = false;
    std::string code;
    int codeLines = 0;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            end = text.size();
        }
        std::string raw = text.substr(start, end - start);
        start = end + 1;
        if (!raw.empty() && raw.back() == '\r') {
            raw.pop_back();
        }
        std::string line = TrimEnd(TrimStart(raw));

        if (line.rfind("```", 0) == 0) {
            flush();
            if (inCode) {
                blocks.push_back({BlockKind::Code, 0, {{code, false, false,
                                                         true}}});
                code.clear();
            }
            inCode = !inCode;
            codeLines = 0;
            continue;
        }
        if (inCode) {
            code += (codeLines++ > 0 ? "\n" : "") + raw;
            continue;
        }

        size_t textStart = 0;
        int number = 0;
        int level = HeadingLevel(line);
        if (line.empty()) {
            flush();
        } else if (IsRule(line)) {
            flush();
            blocks.push_back({BlockKind::Rule, 0, {}});
        } else if (level > 0) {
            add(BlockKind::Heading, level, TrimEnd(line.substr(level)));
        } else if (line.size() > 1 && std::string("-*+").find(line[0]) !=
                                          std::string::npos &&
                   line[1] == ' ') {
            add(BlockKind::Bullet, 0, line.substr(2));
        } else if ((number = ListNumber(line, textStart)) >= 0) {
            add(BlockKind::Numbered, number, line.substr(textStart));
        } else if (line[0] == '>') {
            addLine(BlockKind::Quote, TrimStart(line.substr(1)));
        } else {
            addLine(BlockKind::Paragraph, line);
        }
    }

    // An unclosed fence runs to the end
    if (inCode) {
        blocks.push_back({BlockKind::Code, 0, {{code, false, false, true}}});
    }
    flush();
    return blocks;
}
