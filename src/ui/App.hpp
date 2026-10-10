#pragma once

#include "library/Library.hpp"

#include <cstdint>
#include <memory>
#include <string>

enum class Screen : uint8_t { Library, Editor };

struct LibraryUi {
    LibraryQuery query;
    char search[128] = "";
    bool grid = true;
    char newFolderName[64] = "";
    bool newFolderError = false;
};

/*
 * State shared by every screen. Each screen is drawn by its own
 * function so screens stay independent of each other
 */
struct App {
    App();

    std::unique_ptr<NoteSource> source;
    Library library;

    Screen screen = Screen::Library;
    std::string openNoteId;
    LibraryUi libraryUi;

    int64_t now = 0; // unix seconds, refreshed every frame

    void OpenNote(const std::string& id);

    /*
     * Draws the whole window for this frame
     */
    void Frame();
};

void DrawLibraryScreen(App& app);
void DrawEditorScreen(App& app);
