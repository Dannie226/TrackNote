// Comments on a note: who can change them, threads, resolving, and
// surviving a save and reopen

#include "./Check.hpp"
#include "editor/CommentBoard.hpp"
#include "file/NoteFile.hpp"
#include "model/DiskNoteSource.hpp"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static const Person kDavid{"local:david", "David"};
static const Person kAlex{"local:alex", "Alex"};

static void TestPlacingAComment() {
    CommentBoard board;
    uint64_t id = board.Add(2, 120.5f, -40.0f, kDavid, "Check this step", 1000);
    CHECK(id != 0);

    const Comment* comment = board.Find(id);
    CHECK(comment != nullptr);
    CHECK(comment->author.name == "David");
    CHECK(comment->createdAt == 1000);
    CHECK(comment->page == 2);
    CHECK(comment->x == 120.5f && comment->y == -40.0f);
    CHECK(!comment->resolved);

    // Nothing to post
    CHECK(board.Add(0, 0, 0, kDavid, "", 1000) == 0);
    CHECK(board.Add(0, 0, 0, kDavid, " \n\t", 1000) == 0);
    CHECK(board.Count() == 1);
}

static void TestRepliesStayInTheThread() {
    CommentBoard board;
    uint64_t id = board.Add(0, 0, 0, kDavid, "Is this right?", 1000);
    uint64_t first = board.Reply(id, kAlex, "Yes", 1010);
    uint64_t second = board.Reply(id, kDavid, "Thanks", 1020);
    CHECK(first != 0 && second != 0 && first != second);

    const Comment* comment = board.Find(id);
    CHECK(comment->replies.size() == 2);
    CHECK(comment->replies[0].text == "Yes");
    CHECK(comment->replies[1].author.name == "David");
    CHECK(board.ThreadOf(second) == id);
    CHECK(board.Count() == 1); // replies are not comments of their own

    CHECK(board.Reply(999, kAlex, "Lost", 1) == 0);
    CHECK(board.Reply(id, kAlex, "  ", 1) == 0);
}

static void TestOnlyTheAuthorCanEditOrDelete() {
    CommentBoard board;
    uint64_t id = board.Add(0, 0, 0, kDavid, "Mine", 1000);
    uint64_t reply = board.Reply(id, kAlex, "Theirs", 1010);

    // Another user can't change or remove it
    CHECK(!board.Edit(id, kAlex, "Hijacked", 1100));
    CHECK(!board.Delete(id, kAlex));
    CHECK(board.Find(id)->text == "Mine");

    // The author can
    CHECK(board.Edit(id, kDavid, "Mine, edited", 1100));
    CHECK(board.Find(id)->text == "Mine, edited");
    CHECK(board.Find(id)->editedAt == 1100);

    // The same goes for replies, and the owner of a note has no say
    // over someone else's reply
    CHECK(!board.Edit(reply, kDavid, "Edited for them", 1100));
    CHECK(!board.Delete(reply, kDavid));
    CHECK(board.Edit(reply, kAlex, "Theirs, edited", 1100));
    CHECK(board.Delete(reply, kAlex));
    CHECK(board.Find(id)->replies.empty());

    // Names can repeat, ids can't
    CHECK(!board.Edit(id, Person{"local:other", "David"}, "Nope", 1200));
    CHECK(!board.Edit(id, Person{"", ""}, "Nope", 1200));

    // Can't blank a comment by editing it
    CHECK(!board.Edit(id, kDavid, "", 1200));
    CHECK(board.Find(id)->text == "Mine, edited");

    CHECK(board.Delete(id, kDavid));
    CHECK(board.Count() == 0);
    CHECK(!board.Delete(id, kDavid)); // already gone
}

static void TestDeletingACommentTakesItsReplies() {
    CommentBoard board;
    uint64_t id = board.Add(0, 0, 0, kDavid, "Question", 1000);
    uint64_t reply = board.Reply(id, kAlex, "Answer", 1010);
    CHECK(board.Delete(id, kDavid));
    CHECK(board.Find(id) == nullptr);
    CHECK(board.ThreadOf(reply) == 0);
}

static void TestResolvedCommentsAreHiddenButKept() {
    CommentBoard board;
    uint64_t a = board.Add(0, 1, 1, kDavid, "A", 1000);
    uint64_t b = board.Add(0, 2, 2, kDavid, "B", 1001);
    board.Add(1, 3, 3, kDavid, "C", 1002);

    CHECK(board.OpenOnPage(0).size() == 2);

    // Anyone with access can resolve
    CHECK(board.Resolve(a, kAlex, 2000));
    CHECK(!board.Resolve(a, kAlex, 2001)); // already resolved
    CHECK(board.Find(a)->resolvedBy.name == "Alex");

    CHECK(board.OpenOnPage(0).size() == 1);
    CHECK(board.OpenOnPage(0)[0]->id == b);
    CHECK(board.Open().size() == 2);
    CHECK(board.Resolved().size() == 1);
    CHECK(board.Resolved()[0]->id == a);
    CHECK(board.Count() == 3);

    CHECK(board.Resolve(b, kDavid, 3000));
    CHECK(board.Resolved()[0]->id == b); // most recent first

    CHECK(board.Reopen(a));
    CHECK(!board.Find(a)->resolved);
    CHECK(board.OpenOnPage(0).size() == 1);
    CHECK(!board.Reopen(a));
}

static void TestDeletingAPageDropsItsComments() {
    CommentBoard board;
    board.Add(0, 0, 0, kDavid, "p0", 1);
    board.Add(1, 0, 0, kDavid, "p1", 2);
    board.Add(2, 0, 0, kDavid, "p2", 3);
    board.OnPageDeleted(1);
    CHECK(board.Count() == 2);
    CHECK(board.OpenOnPage(0).size() == 1);
    CHECK(board.OpenOnPage(1).size() == 1);
    CHECK(board.OpenOnPage(1)[0]->text == "p2");
    CHECK(board.OpenOnPage(2).empty());
}

static void TestSavedTracking() {
    CommentBoard board;
    CHECK(board.IsSaved());
    uint64_t id = board.Add(0, 0, 0, kDavid, "x", 1);
    CHECK(!board.IsSaved());
    board.MarkSaved();
    CHECK(board.IsSaved());
    board.Edit(id, kDavid, "x", 2); // nothing changed
    CHECK(board.IsSaved());
    board.Edit(id, kDavid, "y", 3);
    CHECK(!board.IsSaved());
}

static fs::path TempDir() {
    fs::path dir = fs::temp_directory_path() / "tracknote-comment-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

static void TestCommentsSurviveSaveAndReopen() {
    fs::path dir = TempDir();
    std::string path = (dir / "n.trkn").string();

    NoteSummary note;
    note.owner = kDavid;
    note.createdAt = 500;

    CommentBoard board;
    uint64_t a = board.Add(1, 10.25f, 20.5f, kDavid, "First line\nSecond line",
                           1000);
    board.Reply(a, kAlex, "A reply with ünïcode ✓", 1010);
    board.Edit(a, kDavid, "First line\nSecond line (edited)", 1020);
    uint64_t b = board.Add(0, -5.0f, 6.0f, kAlex, "Resolved one", 1030);
    board.Resolve(b, kDavid, 1040);

    CHECK(WriteNoteFile(path, note, UndoTree(), board.All()));

    // Another user opens the same file
    NoteSummary read;
    UndoTree tree;
    std::vector<Comment> loaded;
    CHECK(ReadNoteFile(path, read, &tree, &loaded));
    CHECK(read.owner.name == "David");
    CHECK(loaded.size() == 2);

    CommentBoard reopened;
    reopened.Load(loaded);
    CHECK(reopened.IsSaved());
    const Comment* first = reopened.Find(a);
    CHECK(first != nullptr);
    CHECK(first->text == "First line\nSecond line (edited)");
    CHECK(first->editedAt == 1020);
    CHECK(first->page == 1 && first->x == 10.25f && first->y == 20.5f);
    CHECK(first->author.id == "local:david");
    CHECK(first->replies.size() == 1);
    CHECK(first->replies[0].text == "A reply with ünïcode ✓");
    CHECK(first->replies[0].author.name == "Alex");
    const Comment* second = reopened.Find(b);
    CHECK(second->resolved && second->resolvedAt == 1040);
    CHECK(second->resolvedBy.name == "David");
    CHECK(reopened.OpenOnPage(0).empty()); // resolved, so not on the canvas
    CHECK(reopened.Resolved().size() == 1);

    // New ids don't collide with the ones loaded
    uint64_t replyId = reopened.Find(a)->replies[0].id;
    uint64_t c = reopened.Add(0, 0, 0, kAlex, "New", 2000);
    CHECK(c != a && c != b && c != replyId);
    CHECK(reopened.ThreadOf(replyId) == a);
}

static void TestOldNotesAndBrokenCommentsStillOpen() {
    fs::path dir = TempDir();
    std::string path = (dir / "n.trkn").string();
    NoteSummary note;
    note.owner = kDavid;
    note.createdAt = 500;
    note.tags = {"physics"};

    // No comments written, same as a note from before comments
    CHECK(WriteNoteFile(path, note, UndoTree()));
    NoteSummary read;
    UndoTree tree;
    std::vector<Comment> loaded;
    CHECK(ReadNoteFile(path, read, &tree, &loaded));
    CHECK(loaded.empty());
    CHECK(read.tags.size() == 1 && read.tags[0] == "physics");

    // Cutting the comments short must not stop the note from opening.
    // Rewrite with a comment, then damage the text length in the file
    CommentBoard board;
    board.Add(0, 0, 0, kDavid, "ZZZZ", 1);
    CHECK(WriteNoteFile(path, note, UndoTree(), board.All()));
    std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(file)),
                      std::istreambuf_iterator<char>());
    size_t at = bytes.find("ZZZZ");
    CHECK(at != std::string::npos);
    // The 8 bytes before the text are its length. Make it enormous
    for (int i = 0; i < 8; i++) {
        bytes[at - 8 + i] = static_cast<char>(0xFF);
    }
    file.close();
    std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;

    NoteSummary damaged;
    UndoTree damagedTree;
    std::vector<Comment> none;
    CHECK(ReadNoteFile(path, damaged, &damagedTree, &none));
    CHECK(none.empty());
    CHECK(damaged.tags.size() == 1);
}

static void TestRetaggingKeepsComments() {
    fs::path dir = TempDir();
    DiskNoteSource source(dir);
    NoteSummary note = source.CreateNote("", 100);
    CHECK(!note.id.empty());

    CommentBoard board;
    board.Add(0, 1, 2, source.GetCurrentUser(), "Keep me", 1);
    UndoTree tree;
    CHECK(source.SaveContent(note, tree, board.All()));

    // Tags are written by rereading the saved file
    note.tags.push_back("exam");
    source.SaveTags(note);

    UndoTree reloaded;
    std::vector<Comment> comments;
    CHECK(source.LoadContent(note, reloaded, comments));
    CHECK(comments.size() == 1);
    CHECK(comments[0].text == "Keep me");
}

static void TestChangeCapture() {
    CommentBoard board;
    std::vector<CommentBoard::Change> changes;
    board.SetChangeObserver([&](const CommentBoard::Change& change) { changes.push_back(change); });
    auto id = board.Add(1, 2, 3, kDavid, "question", 10);
    auto reply = board.Reply(id, kAlex, "answer", 11);
    CHECK(board.Edit(reply, kAlex, "updated", 12));
    CHECK(board.Resolve(id, kDavid, 13));
    CHECK(board.Reopen(id));
    CHECK(board.Delete(reply, kAlex));
    CHECK(board.Delete(id, kDavid));
    using Kind = CommentBoard::Change::Kind;
    CHECK(changes.size() == 7);
    if (changes.size() == 7) {
        CHECK(changes[0].kind == Kind::AddThread && changes[0].thread.text == "question");
        CHECK(changes[1].kind == Kind::AddReply && changes[1].messageId == reply);
        CHECK(changes[2].kind == Kind::Edit && changes[2].thread.replies[0].text == "updated");
        CHECK(changes[3].kind == Kind::Resolve && changes[3].thread.resolved);
        CHECK(changes[4].kind == Kind::Reopen && !changes[4].thread.resolved);
        CHECK(changes[5].kind == Kind::DeleteReply && changes[5].messageId == reply);
        CHECK(changes[6].kind == Kind::DeleteThread && changes[6].threadId == id);
    }
    CHECK(!board.Delete(id, kDavid));
    CHECK(board.Add(0, 0, 0, kDavid, "", 0) == 0);
    CHECK(changes.size() == 7);
    board.Load({});
    CHECK(changes.size() == 7);
    board.Add(2, 0, 0, kDavid, "later", 1);
    board.OnPageDeleted(1);
    CHECK(changes.back().kind == Kind::PageDeleted);
    CHECK(changes.back().page == 1);
}

static void TestApplyRemoteChanges() {
    CommentBoard source, target;
    int echoed = 0;
    target.SetChangeObserver([&](const CommentBoard::Change&) { ++echoed; });
    source.SetChangeObserver([&](const CommentBoard::Change& c) { CHECK(target.ApplyRemote(c)); });
    auto id = source.Add(0, 1, 2, kDavid, "question", 1);
    auto reply = source.Reply(id, kAlex, "answer", 2);
    CHECK(source.Edit(reply, kAlex, "edited", 3));
    CHECK(source.Resolve(id, kDavid, 4));
    CHECK(target.Find(id) && target.Find(id)->resolved);
    CHECK(target.Find(id)->replies[0].text == "edited");
    CHECK(source.Reopen(id));
    CHECK(source.Delete(reply, kAlex));
    CHECK(target.Find(id) && target.Find(id)->replies.empty());
    CHECK(source.Delete(id, kDavid));
    CHECK(target.Find(id) == nullptr);
    CHECK(echoed == 0);
    CommentBoard::Change invalid{};
    invalid.kind = CommentBoard::Change::Kind::DeleteThread;
    invalid.threadId = 123;
    CHECK(!target.ApplyRemote(invalid));
}

int main() {
    TestApplyRemoteChanges();
    TestChangeCapture();
    TestPlacingAComment();
    TestRepliesStayInTheThread();
    TestOnlyTheAuthorCanEditOrDelete();
    TestDeletingACommentTakesItsReplies();
    TestResolvedCommentsAreHiddenButKept();
    TestDeletingAPageDropsItsComments();
    TestSavedTracking();
    TestCommentsSurviveSaveAndReopen();
    TestOldNotesAndBrokenCommentsStillOpen();
    TestRetaggingKeepsComments();
    return CheckResult("CommentTests");
}
