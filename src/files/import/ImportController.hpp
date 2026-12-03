#pragma once

#include "files/export/ScreenRect.hpp"
#include "files/import/FileImporter.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

// An imported image on a note's canvas, and the GPU texture the UI made for it
struct PlacedImage {
    FileImporter::Object object;
    uint32_t texture = 0;  // 0 until the UI uploads it
    bool stale = true;     // bitmap changed, texture needs uploading again
    int page = 0;          // the note page it sits on (0-based)
    bool pending = false;  // PDF/SVG not drawn yet, done when its page is shown
    bool failed = false;   // drawing it failed, so don't keep trying
    uint64_t importId = 0; // images from one import share this
};

/*
 * Where an import goes. A PDF with several pages puts its first page on
 * `current` and each of the others on a page made by addPage, so the
 * importer doesn't need to know about the canvas. Without addPage
 * everything goes on `current`
 */
struct PageTarget {
    int current = 0;
    std::function<int()> addPage; // adds a page at the end, returns its index
};

/*
 * Everything about importing that isn't drawing or OpenGL: working out
 * what kind of file it is, placing it on the canvas, keeping the images
 * of each note, and what to tell the person afterwards.
 *
 * Each note gets its own FileImporter so its assets can be written to
 * that note's file on their own. Files dropped on the window are queued
 * and placed on the next editor frame, when the open note is known
 */
class ImportController {
public:
    /*
     * Reads the file and puts it in the middle of the canvas, scaled
     * down to fit. Returns false if the type isn't supported or the
     * file couldn't be read or decoded. Either way the message is set.
     *
     * A PDF becomes one image per PDF page, each on its own note page:
     * the first on pages.current, the rest on new pages. Nothing is
     * added if the PDF can't be opened
     */
    bool Import(const std::string& noteId, const std::string& path,
                const ScreenRect& canvas, const PageTarget& pages = {});

    // For files dropped on the window
    void QueueDrop(const std::vector<std::string>& paths);
    void ImportQueued(const std::string& noteId, const ScreenRect& canvas,
                      const PageTarget& pages = {});

    // Every image of the note, on all its pages. Draw only those whose
    // page is the one showing
    std::vector<PlacedImage>& Images(const std::string& noteId);

    // Draws the PDF/SVG images on this page that haven't been drawn yet.
    // Call when a page is shown, so a long PDF isn't all drawn at once
    void RenderPage(const std::string& noteId, int page);

    // The note lost this page: its images go, and those on later pages
    // move up one
    void DeletePage(const std::string& noteId, int page);

    /*
     * Selecting and moving. Points are in canvas coordinates, the same
     * as the images. Only one image is selected at a time, and only
     * images on the page given can be hit, selected, moved or removed
     */

    // Index of the topmost image on the page under the point, or -1.
    // Respects rotation
    int HitTest(const std::string& noteId, int page, double x, double y);

    // Selects the topmost image under the point and brings it to the
    // front, or clears the selection if there is none. Returns true if
    // an image is now selected
    bool Select(const std::string& noteId, int page, double x, double y);
    void ClearSelection(const std::string& noteId);

    // Index of the selected image if it is on this page, or -1
    int SelectedIndex(const std::string& noteId, int page);

    bool MoveSelected(const std::string& noteId, int page, double dx,
                      double dy);
    bool RemoveSelected(const std::string& noteId, int page);

    // Takes off what the last import added (all the pages of a PDF).
    // Pages that import made stay. Returns false if none. Clears the
    // selection if it was one of them
    bool RemoveLast(const std::string& noteId);

    // Pixels per canvas unit, so PDFs and SVGs stay sharp on high DPI
    // screens. Does nothing if it hasn't changed
    void SetCanvasScale(double pixelsPerUnit);

    // Textures of removed images, for the UI to delete
    std::vector<uint32_t> TakeReleasedTextures();

    /*
     * Which asset type a file name belongs to, from its extension.
     * Other if it isn't one we can import
     */
    static FileImporter::AssetType TypeFromPath(const std::string& path);

    void Cancel();

    // Keeps a note's images when its id changes, like after a rename
    void RenameNote(const std::string& from, const std::string& to);
    const std::string& GetMessage() const { return message; }

private:
    struct NoteImages {
        FileImporter importer;
        std::vector<PlacedImage> images;
        int selected = -1;
        uint64_t nextImportId = 1;
    };

    NoteImages& Note(const std::string& noteId);
    bool RemoveAt(NoteImages& note, size_t index);
    // Where a new image goes on its page, and its size, for the canvas
    void Place(FileImporter::Object& object, FileImporter::AssetType type,
               const NoteImages& note, int page,
               const ScreenRect& canvas) const;

    double scale = 1.0;
    std::map<std::string, NoteImages> notes;
    std::vector<std::string> queued;
    std::vector<uint32_t> released;
    std::string message;
};
