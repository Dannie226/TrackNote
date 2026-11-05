#include "editor/CommentBoard.hpp"

#include <algorithm>

// Text made only of spaces and line breaks is not a comment
static bool IsBlank(const std::string& text) {
    return text.find_first_not_of(" \t\r\n") == std::string::npos;
}

bool CommentBoard::CanModify(const Person& user, const Person& author) {
    return !user.id.empty() && user.id == author.id;
}

uint64_t CommentBoard::Add(int page, float x, float y, const Person& author,
                           const std::string& text, int64_t now) {
    if (IsBlank(text)) {
        return 0;
    }
    Comment comment;
    comment.id = nextId++;
    comment.page = page;
    comment.x = x;
    comment.y = y;
    comment.author = author;
    comment.createdAt = now;
    comment.text = text;
    comments.push_back(std::move(comment));
    revision++;
    return comments.back().id;
}

uint64_t CommentBoard::Reply(uint64_t commentId, const Person& author,
                             const std::string& text, int64_t now) {
    Comment* comment = FindMutable(commentId);
    if (!comment || IsBlank(text)) {
        return 0;
    }
    CommentReply reply;
    reply.id = nextId++;
    reply.author = author;
    reply.createdAt = now;
    reply.text = text;
    comment->replies.push_back(std::move(reply));
    revision++;
    return comment->replies.back().id;
}

bool CommentBoard::Edit(uint64_t id, const Person& user,
                        const std::string& text, int64_t now) {
    if (IsBlank(text)) {
        return false;
    }
    for (Comment& comment : comments) {
        if (comment.id == id) {
            if (!CanModify(user, comment.author)) {
                return false;
            }
            if (comment.text != text) {
                comment.text = text;
                comment.editedAt = now;
                revision++;
            }
            return true;
        }
        for (CommentReply& reply : comment.replies) {
            if (reply.id == id) {
                if (!CanModify(user, reply.author)) {
                    return false;
                }
                if (reply.text != text) {
                    reply.text = text;
                    reply.editedAt = now;
                    revision++;
                }
                return true;
            }
        }
    }
    return false;
}

bool CommentBoard::Delete(uint64_t id, const Person& user) {
    for (auto it = comments.begin(); it != comments.end(); ++it) {
        if (it->id == id) {
            if (!CanModify(user, it->author)) {
                return false;
            }
            comments.erase(it);
            revision++;
            return true;
        }
        for (auto reply = it->replies.begin(); reply != it->replies.end();
             ++reply) {
            if (reply->id == id) {
                if (!CanModify(user, reply->author)) {
                    return false;
                }
                it->replies.erase(reply);
                revision++;
                return true;
            }
        }
    }
    return false;
}

bool CommentBoard::Resolve(uint64_t commentId, const Person& user,
                           int64_t now) {
    Comment* comment = FindMutable(commentId);
    if (!comment || comment->resolved) {
        return false;
    }
    comment->resolved = true;
    comment->resolvedAt = now;
    comment->resolvedBy = user;
    revision++;
    return true;
}

bool CommentBoard::Reopen(uint64_t commentId) {
    Comment* comment = FindMutable(commentId);
    if (!comment || !comment->resolved) {
        return false;
    }
    comment->resolved = false;
    comment->resolvedAt = 0;
    comment->resolvedBy = Person{};
    revision++;
    return true;
}

const Comment* CommentBoard::Find(uint64_t commentId) const {
    for (const Comment& comment : comments) {
        if (comment.id == commentId) {
            return &comment;
        }
    }
    return nullptr;
}

Comment* CommentBoard::FindMutable(uint64_t commentId) {
    return const_cast<Comment*>(
        static_cast<const CommentBoard*>(this)->Find(commentId));
}

uint64_t CommentBoard::ThreadOf(uint64_t id) const {
    for (const Comment& comment : comments) {
        if (comment.id == id) {
            return comment.id;
        }
        for (const CommentReply& reply : comment.replies) {
            if (reply.id == id) {
                return comment.id;
            }
        }
    }
    return 0;
}

std::vector<const Comment*> CommentBoard::OpenOnPage(int page) const {
    std::vector<const Comment*> found;
    for (const Comment& comment : comments) {
        if (!comment.resolved && comment.page == page) {
            found.push_back(&comment);
        }
    }
    return found;
}

std::vector<const Comment*> CommentBoard::Open() const {
    std::vector<const Comment*> found;
    for (const Comment& comment : comments) {
        if (!comment.resolved) {
            found.push_back(&comment);
        }
    }
    return found;
}

std::vector<const Comment*> CommentBoard::Resolved() const {
    std::vector<const Comment*> found;
    for (const Comment& comment : comments) {
        if (comment.resolved) {
            found.push_back(&comment);
        }
    }
    std::stable_sort(found.begin(), found.end(),
                     [](const Comment* a, const Comment* b) {
                         return a->resolvedAt > b->resolvedAt;
                     });
    return found;
}

void CommentBoard::OnPageDeleted(int page) {
    size_t before = comments.size();
    comments.erase(std::remove_if(comments.begin(), comments.end(),
                                  [page](const Comment& c) {
                                      return c.page == page;
                                  }),
                   comments.end());
    bool moved = false;
    for (Comment& comment : comments) {
        if (comment.page > page) {
            comment.page--;
            moved = true;
        }
    }
    if (moved || comments.size() != before) {
        revision++;
    }
}

void CommentBoard::Load(std::vector<Comment> loaded) {
    comments = std::move(loaded);
    nextId = 1;
    for (const Comment& comment : comments) {
        nextId = std::max(nextId, comment.id + 1);
        for (const CommentReply& reply : comment.replies) {
            nextId = std::max(nextId, reply.id + 1);
        }
    }
    revision++;
    MarkSaved();
}
