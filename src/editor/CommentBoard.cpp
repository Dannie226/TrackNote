#include "editor/CommentBoard.hpp"

#include <algorithm>
#include <limits>
#include <random>

// Text made only of spaces and line breaks is not a comment
static bool IsBlank(const std::string& text) {
    return text.find_first_not_of(" \t\r\n") == std::string::npos;
}

void CommentBoard::NotifyThread(Change::Kind kind, const Comment& thread,
                                uint64_t messageId) {
    if (changeObserver)
        changeObserver({kind, thread.id, messageId, thread.page, thread});
}

bool CommentBoard::ApplyRemote(const Change& change) {
    using Kind = Change::Kind;
    if (change.kind == Kind::PageDeleted) {
        if (change.page < 0)
            return false;
        auto observer = std::move(changeObserver);
        OnPageDeleted(change.page);
        changeObserver = std::move(observer);
        return true;
    }
    auto it =
        std::find_if(comments.begin(), comments.end(),
                     [&](const Comment& c) { return c.id == change.threadId; });
    if (change.kind == Kind::AddThread) {
        if (it != comments.end() || ThreadOf(change.threadId) != 0 ||
            change.threadId == 0 || change.thread.id != change.threadId ||
            !change.thread.replies.empty() ||
            change.threadId == std::numeric_limits<uint64_t>::max())
            return false;
        comments.push_back(change.thread);
        if (change.threadId < (uint64_t{1} << 62))
            nextId = std::max(nextId, change.threadId + 1);
    } else if (it == comments.end()) {
        return false;
    } else if (change.kind == Kind::DeleteThread) {
        comments.erase(it);
    } else if (change.kind == Kind::Resolve || change.kind == Kind::Reopen) {
        if (change.thread.id != change.threadId)
            return false;
        it->resolved = change.thread.resolved;
        it->resolvedAt = change.thread.resolvedAt;
        it->resolvedBy = change.thread.resolvedBy;
    } else {
        if (change.thread.id != change.threadId)
            return false;
        auto from = std::find_if(
            change.thread.replies.begin(), change.thread.replies.end(),
            [&](const CommentReply& r) { return r.id == change.messageId; });
        auto target = std::find_if(
            it->replies.begin(), it->replies.end(),
            [&](const CommentReply& r) { return r.id == change.messageId; });
        if (change.kind == Kind::AddReply) {
            if (from == change.thread.replies.end() ||
                target != it->replies.end() ||
                ThreadOf(change.messageId) != 0 || change.messageId == 0 ||
                change.messageId == std::numeric_limits<uint64_t>::max())
                return false;
            it->replies.push_back(*from);
            if (change.messageId < (uint64_t{1} << 62))
                nextId = std::max(nextId, change.messageId + 1);
        } else if (change.kind == Kind::DeleteReply) {
            if (target == it->replies.end())
                return false;
            it->replies.erase(target);
        } else if (change.kind == Kind::Edit) {
            if (change.messageId == change.threadId) {
                it->text = change.thread.text;
                it->editedAt = change.thread.editedAt;
            } else {
                if (target == it->replies.end() ||
                    from == change.thread.replies.end())
                    return false;
                target->text = from->text;
                target->editedAt = from->editedAt;
            }
        } else
            return false;
    }
    revision++;
    return true;
}

uint64_t CommentBoard::NewId() {
    if (!collaborationIds)
        return nextId++;
    static thread_local std::mt19937_64 random(std::random_device{}());
    return (random() & ((uint64_t{1} << 62) - 1)) | (uint64_t{1} << 62);
}

void CommentBoard::CopyFrom(const CommentBoard& source) {
    comments = source.comments;
    nextId = source.nextId;
    revision = source.revision;
    savedRevision = source.savedRevision;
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
    comment.id = NewId();
    comment.page = page;
    comment.x = x;
    comment.y = y;
    comment.author = author;
    comment.createdAt = now;
    comment.text = text;
    comments.push_back(std::move(comment));
    revision++;
    NotifyThread(Change::Kind::AddThread, comments.back(), comments.back().id);
    return comments.back().id;
}

uint64_t CommentBoard::Reply(uint64_t commentId, const Person& author,
                             const std::string& text, int64_t now) {
    Comment* comment = FindMutable(commentId);
    if (!comment || IsBlank(text)) {
        return 0;
    }
    CommentReply reply;
    reply.id = NewId();
    reply.author = author;
    reply.createdAt = now;
    reply.text = text;
    comment->replies.push_back(std::move(reply));
    revision++;
    NotifyThread(Change::Kind::AddReply, *comment, comment->replies.back().id);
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
                NotifyThread(Change::Kind::Edit, comment, id);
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
                    NotifyThread(Change::Kind::Edit, comment, id);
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
            uint64_t threadId = it->id;
            int page = it->page;
            comments.erase(it);
            revision++;
            if (changeObserver)
                changeObserver(
                    {Change::Kind::DeleteThread, threadId, id, page, {}});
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
                NotifyThread(Change::Kind::DeleteReply, *it, id);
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
    NotifyThread(Change::Kind::Resolve, *comment, commentId);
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
    NotifyThread(Change::Kind::Reopen, *comment, commentId);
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
    comments.erase(
        std::remove_if(comments.begin(), comments.end(),
                       [page](const Comment& c) { return c.page == page; }),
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
        if (changeObserver)
            changeObserver({Change::Kind::PageDeleted, 0, 0, page, {}});
    }
}

void CommentBoard::Load(std::vector<Comment> loaded) {
    comments = std::move(loaded);
    nextId = 1;
    for (const Comment& comment : comments) {
        if (comment.id < (uint64_t{1} << 62))
            nextId = std::max(nextId, comment.id + 1);
        for (const CommentReply& reply : comment.replies) {
            if (reply.id < (uint64_t{1} << 62))
                nextId = std::max(nextId, reply.id + 1);
        }
    }
    revision++;
    MarkSaved();
}
