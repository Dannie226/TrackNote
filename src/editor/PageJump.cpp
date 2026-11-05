#include "editor/PageJump.hpp"

#include <algorithm>
#include <cctype>

int ParsePageNumber(const std::string& text, int pageCount,
                    std::string& error) {
    size_t start = text.find_first_not_of(' ');
    std::string number =
        start == std::string::npos
            ? ""
            : text.substr(start, text.find_last_not_of(' ') - start + 1);
    if (number.empty() ||
        !std::all_of(number.begin(), number.end(),
                     [](unsigned char c) { return std::isdigit(c); })) {
        error = "Enter a page number";
        return -1;
    }
    // Long enough to overflow an int is past the end anyway
    int page = number.size() > 9 ? 0 : std::stoi(number);
    if (page < 1 || page > pageCount) {
        error = "There's no page " + number + ". This note has " +
                std::to_string(pageCount) +
                (pageCount == 1 ? " page" : " pages");
        return -1;
    }
    error.clear();
    return page - 1;
}
