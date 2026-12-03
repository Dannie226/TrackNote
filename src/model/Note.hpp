#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct Person {
    std::string id;
    std::string name;
};

struct NoteCopyInfo {
    std::string fileName;
    std::string owner;
    std::string copyTime; // RFC 3339 from the server
};

using NoteCopySources = std::map<std::string, NoteCopyInfo>;

// The paper behind every page of a note
enum class PageBackground : uint8_t { Blank, Lined, Grid, Dotted };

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
    Person owner;
    bool viewOnly = false; // shared with the user to read, not edit
    PageBackground background = PageBackground::Blank;
};

struct Folder {
    std::string id;
    std::string name;
    std::string parentId; // empty means the library root
};
