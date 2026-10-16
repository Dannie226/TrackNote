#pragma once

#include "files/export/ScreenRect.hpp"
#include "files/import/FileImporter.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

// An imported image on a note's canvas, and the GPU texture the UI made for it
struct PlacedImage {
    FileImporter::Object object;
    uint32_t texture = 0; // 0 until the UI uploads it
    bool stale = true;    // bitmap changed, texture needs uploading again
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
     * file couldn't be read or decoded. Either way the message is set
     */
    bool Import(const std::string& noteId, const std::string& path,
                const ScreenRect& canvas);

    // For files dropped on the window
    void QueueDrop(const std::vector<std::string>& paths);
    void ImportQueued(const std::string& noteId, const ScreenRect& canvas);

    std::vector<PlacedImage>& Images(const std::string& noteId);

    /*
     * Selecting and moving. Points are in canvas coordinates, the same
     * as the images. Only one image is selected at a time
     */

    // Index of the topmost image under the point, or -1. Respects rotation
    int HitTest(const std::string& noteId, double x, double y);

    // Selects the topmost image under the point and brings it to the
    // front, or clears the selection if there is none. Returns true if
    // an image is now selected
    bool Select(const std::string& noteId, double x, double y);
    void ClearSelection(const std::string& noteId);

    // Index of the selected image, or -1
    int SelectedIndex(const std::string& noteId);

    bool MoveSelected(const std::string& noteId, double dx, double dy);
    bool RemoveSelected(const std::string& noteId);

    // Takes off the image that was added last. Returns false if none.
    // Clears the selection if it was the selected one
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
    };

    NoteImages& Note(const std::string& noteId);
    bool RemoveAt(NoteImages& note, size_t index);

    double scale = 1.0;
    std::map<std::string, NoteImages> notes;
    std::vector<std::string> queued;
    std::vector<uint32_t> released;
    std::string message;
};
