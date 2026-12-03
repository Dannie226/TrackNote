#pragma once

#include "model/Comment.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

/*
 * Every comment on one note, and the rules for changing them. Plain
 * logic with no UI, so it can be tested without a window.
 *
 * Ids are shared by comments and replies and are never reused, so a
 * thread can be found by the id of any message in it.
 *
 * Pointers returned by Find, the lists below and All() are only good
 * until the next change to the board. Keep ids, not pointers
 */
class CommentBoard {
public:
    struct Change {
        // PageDeleted is a derived effect of Canvas::deletePage; consumers
        // observing both sources should apply the page deletion only once.
        enum class Kind {
            AddThread,
            AddReply,
            Edit,
            DeleteThread,
            DeleteReply,
            Resolve,
            Reopen,
            PageDeleted
        } kind;
        uint64_t threadId = 0;
        uint64_t messageId = 0;
        int page = 0;
        // The resulting thread, except for thread and page deletion.
        Comment thread;
    };
    using ChangeObserver = std::function<void(const Change&)>;
    // Called after a change. Load is initialization and emits no event.
    // The callback must not mutate this board reentrantly.
    void SetChangeObserver(ChangeObserver observer) {
        changeObserver = std::move(observer);
    }
    // Applies a validated remote event without emitting a local change.
    // Returns false without modifying the board when its target is invalid.
    bool ApplyRemote(const Change& change);
    void UseCollaborationIds(bool enabled) { collaborationIds = enabled; }
    void CopyFrom(const CommentBoard& source);
    /*
     * Only the person who wrote a message can edit or delete it.
     * People are matched by id, since names can repeat
     */
    static bool CanModify(const Person& user, const Person& author);

    /*
     * Pins a new comment to a spot on a page. Returns its id, or 0 if
     * the text is empty
     */
    uint64_t Add(int page, float x, float y, const Person& author,
                 const std::string& text, int64_t now);

    /*
     * Adds a reply to the end of a comment's thread. Returns its id, or
     * 0 if the text is empty or the comment doesn't exist
     */
    uint64_t Reply(uint64_t commentId, const Person& author,
                   const std::string& text, int64_t now);

    /*
     * Takes the id of a comment or of a reply. Returns false, and
     * changes nothing, if there is no such message, the user didn't
     * write it, or the new text is empty
     */
    bool Edit(uint64_t id, const Person& user, const std::string& text,
              int64_t now);

    /*
     * Deleting a comment takes its replies with it. Same rules as Edit
     */
    bool Delete(uint64_t id, const Person& user);

    /*
     * Anyone who can open the note can resolve or reopen a thread.
     * Resolved comments are kept, but are not shown on the canvas.
     * Return false if there is no such comment or it was already in
     * that state
     */
    bool Resolve(uint64_t commentId, const Person& user, int64_t now);
    bool Reopen(uint64_t commentId);

    const Comment* Find(uint64_t commentId) const;

    /*
     * The comment a message belongs to, given the id of the comment or
     * of one of its replies. 0 if there is none
     */
    uint64_t ThreadOf(uint64_t id) const;

    /*
     * Unresolved comments on a page, which are the ones drawn on the
     * canvas, oldest first
     */
    std::vector<const Comment*> OpenOnPage(int page) const;

    /*
     * For the comments panel, oldest first for open comments and most
     * recently resolved first for resolved ones
     */
    std::vector<const Comment*> Open() const;
    std::vector<const Comment*> Resolved() const;

    const std::vector<Comment>& All() const { return comments; }
    size_t Count() const { return comments.size(); }

    /*
     * Keeps comments in step with pages: the comments on a deleted
     * page go with it and later pages move up by one
     */
    void OnPageDeleted(int page);

    /*
     * Replaces everything, for reading a note into. This is the saved
     * state, so the board is not changed afterwards
     */
    void Load(std::vector<Comment> loaded);

    /*
     * Changed since last loaded or saved
     */
    bool IsSaved() const { return revision == savedRevision; }
    void MarkSaved() { savedRevision = revision; }
    // Goes up with every change, so it tells whether the comments changed
    uint64_t Revision() const { return revision; }

private:
    void NotifyThread(Change::Kind kind, const Comment& thread,
                      uint64_t messageId);
    Comment* FindMutable(uint64_t commentId);

    std::vector<Comment> comments;
    uint64_t nextId = 1;
    uint64_t revision = 0;
    uint64_t savedRevision = 0;
    ChangeObserver changeObserver;
    bool collaborationIds = false;
    uint64_t NewId();
};
