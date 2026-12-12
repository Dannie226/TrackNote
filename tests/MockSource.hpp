#include "model/NoteSource.hpp"

class MockNoteSource : public NoteSource {
public:
    explicit MockNoteSource(int64_t now) : now(now) {}

    Person GetCurrentUser() const override;
    std::vector<Folder> LoadFolders() override;
    std::vector<NoteSummary> LoadNotes() override;
    Folder CreateFolder(const std::string& name,
                        const std::string& parentId) override;
    NoteSummary CreateNote(const std::string& folderId, int64_t now) override;
    NoteSummary RenameNote(const NoteSummary& note,
                           const std::string& title) override;
    void SaveNote(const NoteSummary&) override {}
    bool LoadContent(const NoteSummary&, UndoTree&,
                     std::vector<Comment>&) override {
        return false;
    }
    bool SaveContent(const NoteSummary&, const UndoTree&,
                     const std::vector<Comment>&) override {
        return false;
    }
    void SaveTags(const NoteSummary&) override {}
    bool DeleteNote(const NoteSummary&) override { return true; }
    // Sample notes only live in memory, so there's nowhere to put a file
    NoteSummary AddNoteFile(const std::string&, const std::string&) override {
        return {};
    }

private:
    int64_t now;
    int nextId = 1;
};
