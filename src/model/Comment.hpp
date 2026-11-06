#pragma once

#include "model/Note.hpp"

#include <cstdint>
#include <string>
#include <vector>

/*
 * One message in a comment thread. The first message is the Comment
 * itself, everything after it is a reply
 */
struct CommentReply {
    uint64_t id = 0;
    Person author;
    int64_t createdAt = 0; // unix seconds
    int64_t editedAt = 0;  // 0 if it was never edited
    std::string text;
};

/*
 * A comment pinned to a spot on a page, in canvas coordinates so it
 * stays put when the view is panned or zoomed. Comments are kept apart
 * from the strokes and the undo tree: undoing a stroke never removes
 * somebody else's comment
 */
struct Comment {
    uint64_t id = 0;
    int page = 0;
    float x = 0.0f;
    float y = 0.0f;
    Person author;
    int64_t createdAt = 0;
    int64_t editedAt = 0;
    std::string text;

    bool resolved = false;
    int64_t resolvedAt = 0;
    Person resolvedBy;

    std::vector<CommentReply> replies;
};
