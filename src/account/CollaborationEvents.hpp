#pragma once
#include "editor/Canvas.hpp"
#include <string>
#include <vector>

std::string EncodeHistoryChange(UndoTree::ChangeKind kind, const Action& action,
                                const Canvas* canvas = nullptr);
std::string EncodeCommentChange(const CommentBoard::Change& change,
                                const Canvas* canvas = nullptr);
std::string EncodeStructureChange(const Canvas::StructureChange& change);

// Reassembles complete logical events in completion order. Incomplete events
// remain absent until later chunks arrive. False indicates malformed chunks.
bool ReassembleCollaborationEvents(const std::vector<std::string>& chunks,
                                   std::vector<std::string>& events,
                                   bool requireComplete = false);

struct DecodedCollaborationEvent {
    enum class Category { History, Comment, Structure } category;
    UndoTree::ChangeKind historyKind = UndoTree::ChangeKind::Add;
    Action action;
    uint64_t commentPageId = 0;
    CommentBoard::Change comment{};
    Canvas::StructureChange structure{};
};
// Does not modify out when the event is invalid.
bool DecodeCollaborationEvent(const std::string& encoded,
                              DecodedCollaborationEvent& out);

// Rebuilds a scratch canvas from the session baseline and ordered updates.
bool ReplayCollaboration(const Canvas& baseline,
                         const std::vector<std::string>& chunks, Canvas& result,
                         size_t savedEvents = 0);
