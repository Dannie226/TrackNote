#include "./ExportPath.hpp"

#include <cctype>
#include <filesystem>

std::string SafeFileName(const std::string& title) {
    std::string name;
    for (char c : title) {
        bool plain = std::isalnum(static_cast<unsigned char>(c)) || c == ' ' ||
                     c == '-' || c == '_';
        name += plain ? c : '_';
    }

    // Spaces at the ends are easy to lose and awkward on some systems
    size_t first = name.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "note";
    }
    return name.substr(first, name.find_last_not_of(' ') - first + 1);
}

std::string UniquePath(const std::string& folder, const std::string& name,
                       const std::string& extension) {
    std::filesystem::path base = folder.empty() ? "." : folder;
    std::filesystem::path path = base / (name + extension);
    for (int n = 2; std::filesystem::exists(path); n++) {
        path = base / (name + " (" + std::to_string(n) + ")" + extension);
    }
    return path.string();
}
