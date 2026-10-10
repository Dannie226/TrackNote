#pragma once

#include <cstdint>
#include <string>
#include <vector>

/*
 * What the library shows about a note, without loading its strokes
 */
struct NoteSummary {
    std::string id;
    std::string title;
    std::string folderId;
    std::vector<std::string> tags;
    int64_t createdAt = 0; // unix seconds
    int64_t editedAt = 0;
    int64_t openedAt = 0;
    bool favorite = false;
};

struct Folder {
    std::string id;
    std::string name;
    std::string parentId; // empty means the library root
};
