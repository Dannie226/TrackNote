#pragma once

#include "editor/Canvas.hpp"
#include "files/export/ExportController.hpp"
#include "files/import/ImportController.hpp"
#include "library/Library.hpp"
#include "tools/ColorOptions.hpp"
#include "ui/Theme.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <string>

enum class Screen : uint8_t { Library, Editor, Marketplace };

struct LibraryUi {
    LibraryQuery query;
    char search[128] = "";
    bool grid = true;
    char newFolderName[64] = "";
    bool newFolderError = false;
    char notesFolder[512] = "";
    std::string notesFolderError;
};

// What the editor toolbar controls
struct EditorUi {
    Tool tool = Tool::Pen;
    Color color = Color(0x1F2937);
    float width = 4.0f;
    bool showCue = false;
    bool shapeTool = false;
    bool selectTool = false; // moves imported images instead of drawing
    bool showShapes = false;
    ShapeParams shape = {ShapeKind::Rectangle, 200.0f, 200.0f};
    RecentColors recentColors;
    std::map<std::string, Canvas> canvases; // by note id, kept until exit

    ScreenRect canvasRect; // where the canvas was drawn this frame
    ExportController exporter;
    char exportPath[512] = "";
    ImportController importer;
    char importPath[512] = "";
};

// Plugins are a backlog story, so installs only last until exit
struct MarketplaceUi {
    char search[128] = "";
    int category = 0;
    std::map<std::string, bool> installed; // by plugin id
};

/*
 * State shared by every screen. Each screen is drawn by its own
 * function so screens stay independent of each other
 */
struct App {
    /*
     * An empty folder shows the sample notes
     */
    explicit App(const std::string& notesFolder);

    Fonts fonts;
    std::unique_ptr<NoteSource> source;
    Library library;

    Screen screen = Screen::Library;
    std::string openNoteId;
    LibraryUi libraryUi;
    EditorUi editorUi;
    MarketplaceUi marketplaceUi;

    int64_t now = 0; // unix seconds, refreshed every frame

    void OpenNote(const std::string& id);

    /*
     * Returns false and keeps the current notes if the folder
     * doesn't exist
     */
    bool UseNotesFolder(const std::string& path);
    void UseSampleNotes();

    /*
     * Draws the whole window for this frame
     */
    void Frame();
};

void DrawLibraryScreen(App& app);
void DrawEditorScreen(App& app);
void DrawMarketplaceScreen(App& app);
void DrawSidebar(App& app, float width);
