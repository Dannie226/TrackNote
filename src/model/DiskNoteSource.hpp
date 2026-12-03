#pragma once

#include "./NoteSource.hpp"

#include <filesystem>
#include <map>

/*
 * Finds .trkn notes under a root folder. Each subfolder becomes a
 * library folder. Tags, the creation date and the owner are stored in
 * each note. Favorites and open times are per user, so they're kept in
 * an index file at the root.
 * Ids are paths relative to the root, like "Courses/Calc 1.trkn"
 */
class DiskNoteSource : public NoteSource {
public:
    static constexpr const char* kExtension = ".trkn";
    static constexpr const char* kIndexName = ".tracknote-library";

    explicit DiskNoteSource(std::filesystem::path root);

    const std::filesystem::path& GetRoot() const { return root; }

    Person GetCurrentUser() const override;
    std::vector<Folder> LoadFolders() override;
    std::vector<NoteSummary> LoadNotes() override;
    Folder CreateFolder(const std::string& name,
                        const std::string& parentId) override;
    NoteSummary CreateNote(const std::string& folderId, int64_t now) override;
    NoteSummary RenameNote(const NoteSummary& note,
                           const std::string& title) override;
    NoteSummary CopyNote(const NoteSummary& note,
                         const std::string& destination, int64_t now) override;
    NoteSummary MoveNote(const NoteSummary& note,
                         const std::string& folderId) override;
    void SaveNote(const NoteSummary& note) override;
    bool LoadContent(const NoteSummary& note, UndoTree& tree,
                     std::vector<Comment>& comments) override;
    bool SaveContent(const NoteSummary& note, const UndoTree& tree,
                     const std::vector<Comment>& comments) override;
    void SaveTags(const NoteSummary& note) override;
    bool DeleteNote(const NoteSummary& note) override;
    /*
     * Folders in the id that don't exist yet are made. The id comes
     * from the server, so only plain names that stay inside the root
     * and end in .trkn are used
     */
    NoteSummary AddNoteFile(const std::string& id,
                            const std::string& bytes) override;

    /*
     * True if the file starts with the TRKN magic number
     */
    static bool IsNoteFile(const std::filesystem::path& path);

    /*
     * A path like "Courses/Calc 1.trkn": names split by /, none empty,
     * hidden, . or .., or with \ : or control characters, ending in .trkn
     */
    static bool IsSafeNoteId(const std::string& id);

private:
    void ReadIndex();
    void WriteIndex() const;

    std::filesystem::path root;
    Person user;
    std::map<std::string, NoteSummary> index;
};
