#include "./App.hpp"

#include "model/DiskNoteSource.hpp"
#include "plugins/PluginPaths.hpp"

#include "imgui.h"

#include <cstdio>
#include <ctime>
#include <filesystem>

App::App(const std::string& notesFolder)
    : fonts(LoadTheme()), now(std::time(nullptr)),
      pluginHost([this] { return OpenCanvas(); },
                 [this]() -> const Camera* {
                     // The camera only shows the note it was fitted to
                     bool shown = OpenCanvas() &&
                                  editorUi.cameraNoteId == openNoteId;
                     return shown ? &editorUi.camera : nullptr;
                 }),
      plugins(pluginHost) {
    if (notesFolder.empty() || !UseNotesFolder(notesFolder)) {
        UseSampleNotes();
    }
    LoadPlugins();
}

void App::LoadPlugins() {
    pluginHost.ClearLog();
    pluginsFolder = DefaultPluginsFolder();
    if (pluginsFolder.empty()) {
        plugins.Unload();
        installedPluginIds.clear();
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(
        std::filesystem::u8path(pluginsFolder), error);
    plugins.LoadFolder(pluginsFolder);
    // Kept so the marketplace can ask every frame without reading the disk
    installedPluginIds.clear();
    for (const PluginInfo& info : plugins.Plugins()) {
        if (!info.manifest.id.empty()) {
            installedPluginIds.insert(info.manifest.id);
        }
    }
}

bool App::HasPlugin(const std::string& id) const {
    return installedPluginIds.count(id) > 0;
}

bool App::ImportPlugin(const DownloadedPlugin& download) {
    marketplaceUi.installError.clear();
    marketplaceUi.installWarning.clear();

    std::string folder =
        pluginsFolder.empty() ? DefaultPluginsFolder() : pluginsFolder;
    ImportResult result = ::ImportDownloadedPlugin(download, folder);
    if (!result.ok) {
        marketplaceUi.installError = result.error;
        return false;
    }

    // Loading again is what makes it work without the user pressing
    // Reload. It also picks up the plugins that need this one
    LoadPlugins();
    for (const PluginInfo& info : plugins.Plugins()) {
        if (info.manifest.id != result.manifest.id || info.running) {
            continue;
        }
        marketplaceUi.installWarning =
            "\"" + result.manifest.name + "\" is installed but isn't running";
        if (!info.problems.empty()) {
            marketplaceUi.installWarning += ": " + info.problems.front();
        }
    }
    return true;
}

Canvas* App::OpenCanvas() {
    if (openNoteId.empty()) {
        return nullptr;
    }
    auto canvas = editorUi.canvases.find(openNoteId);
    return canvas == editorUi.canvases.end() ? nullptr : &canvas->second;
}

bool App::UseNotesFolder(const std::string& path) {
    std::error_code error;
    if (!std::filesystem::is_directory(path, error)) {
        libraryUi.notesFolderError = "Not a folder: " + path;
        return false;
    }

    // Load before swapping so the library never points at a freed source
    auto disk = std::make_unique<DiskNoteSource>(path);
    library.Load(*disk);
    source = std::move(disk);
    // Ids are paths inside the folder, so another folder can reuse them
    editorUi.canvases.clear();
    libraryUi.query = {};
    libraryUi.notesFolderError.clear();
    snprintf(libraryUi.notesFolder, sizeof(libraryUi.notesFolder), "%s",
             path.c_str());
    return true;
}

void App::UseSampleNotes() {
    auto mock = std::make_unique<MockNoteSource>(now);
    library.Load(*mock);
    source = std::move(mock);
    editorUi.canvases.clear();
    libraryUi.query = {};
    libraryUi.notesFolder[0] = '\0';
}

void App::OpenNote(const std::string& id) {
    library.MarkOpened(id, now);
    openNoteId = id;
    screen = Screen::Editor;

    auto [it, added] = editorUi.canvases.try_emplace(id);
    if (added) {
        Canvas& canvas = it->second;
        if (library.LoadContent(id, canvas.GetTree())) {
            canvas.Replay();
        }
        canvas.MarkSaved();
    }
}

bool App::SaveOpenNote() {
    auto canvas = editorUi.canvases.find(openNoteId);
    if (canvas == editorUi.canvases.end()) {
        return false;
    }
    canvas->second.EndErase();
    if (!library.SaveContent(openNoteId, canvas->second.GetTree(), now)) {
        editorUi.saveError = libraryUi.notesFolder[0] == '\0'
                                 ? "Sample notes can't be saved. Choose a "
                                   "notes folder in the library"
                                 : "Couldn't write the note file";
        return false;
    }
    canvas->second.MarkSaved();
    editorUi.saveError.clear();
    return true;
}

bool App::RenameOpenNote(const std::string& title) {
    std::string id = library.RenameNote(openNoteId, title);
    if (id.empty()) {
        editorUi.renameError =
            "That name is taken, blank, or has / \\ : or a leading dot";
        return false;
    }
    if (id != openNoteId) {
        // Canvases can't be moved, so their map node is re-keyed
        auto node = editorUi.canvases.extract(openNoteId);
        if (!node.empty()) {
            node.key() = id;
            editorUi.canvases.insert(std::move(node));
        }
        editorUi.importer.RenameNote(openNoteId, id);
        if (editorUi.cameraNoteId == openNoteId) {
            editorUi.cameraNoteId = id;
        }
        openNoteId = id;
    }
    editorUi.renameError.clear();
    return true;
}

// The editor lays out its own rows, so the bands behind the title row
// and the toolbar are drawn here, sized from the same style values
static void DrawEditorBands() {
    const ImGuiStyle& style = ImGui::GetStyle();
    ImVec2 pos = ImGui::GetWindowPos();
    float right = pos.x + ImGui::GetWindowWidth();
    float row = ImGui::GetFrameHeight();
    float title = pos.y + style.WindowPadding.y + row + style.ItemSpacing.y / 2;
    float toolbar = title + row + style.ItemSpacing.y;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, ImVec2(right, title), Palette::HeaderBg);
    draw->AddRectFilled(ImVec2(pos.x, title), ImVec2(right, toolbar),
                        Palette::BarBg);
}

void App::Frame() {
    now = std::time(nullptr);

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    // The library places everything itself, from the window's corner
    bool padded = screen == Screen::Editor;
    if (!padded) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    }
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    if (!padded) {
        ImGui::PopStyleVar();
    }

    switch (screen) {
    case Screen::Library:
        DrawLibraryScreen(*this);
        break;
    case Screen::Editor:
        DrawEditorBands();
        DrawEditorScreen(*this);
        break;
    case Screen::Marketplace:
        DrawMarketplaceScreen(*this);
        break;
    case Screen::Plugins:
        DrawPluginsScreen(*this);
        break;
    }

    ImGui::End();
}
