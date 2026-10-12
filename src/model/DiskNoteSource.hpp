#pragma once

#include "./NoteSource.hpp"

#include <filesystem>
#include <map>

/*
 * Finds .trkn notes under a root folder. Each subfolder becomes a
 * library folder. Favorites, owners, and open times are kept in an
 * index file at the root so the note format doesn't need to change.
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
    void SaveNote(const NoteSummary& note) override;

    /*
     * True if the file starts with the TRKN magic number
     */
    static bool IsNoteFile(const std::filesystem::path& path);

  private:
    void ReadIndex();
    void WriteIndex() const;

    std::filesystem::path root;
    Person user;
    std::map<std::string, NoteSummary> index;
};
