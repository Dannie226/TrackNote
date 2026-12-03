#include "./ImportController.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <exception>
#include <filesystem>

namespace {

// How much of the canvas a new image may cover, and where it is placed
// when the canvas hasn't been drawn yet
constexpr float kFitFraction = 0.6f;
constexpr float kFallbackWidth = 800.0f;
constexpr float kFallbackHeight = 600.0f;
constexpr float kStagger = 24.0f;

std::string FileName(const std::string& path) {
    return std::filesystem::path(path).filename().string();
}

} // namespace

FileImporter::AssetType
ImportController::TypeFromPath(const std::string& path) {
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (ext == ".png")
        return FileImporter::AssetType::Png;
    if (ext == ".jpg" || ext == ".jpeg")
        return FileImporter::AssetType::Jpeg;
    if (ext == ".gif")
        return FileImporter::AssetType::Gif;
    if (ext == ".pdf")
        return FileImporter::AssetType::Pdf;
    if (ext == ".svg")
        return FileImporter::AssetType::Svg;
    return FileImporter::AssetType::Other;
}

ImportController::NoteImages&
ImportController::Note(const std::string& noteId) {
    auto [it, added] = notes.try_emplace(noteId);
    if (added) {
        it->second.importer.setCanvasScale(scale);
    }
    return it->second;
}

void ImportController::Place(FileImporter::Object& object,
                             FileImporter::AssetType type,
                             const NoteImages& note, int page,
                             const ScreenRect& canvas) const {
    float canvasW = canvas.width > 0 ? canvas.width : kFallbackWidth;
    float canvasH = canvas.height > 0 ? canvas.height : kFallbackHeight;

    // PDFs and SVGs are drawn into the box and centred inside it. A
    // bitmap is its own size, so shrink the box to the picture
    if (type != FileImporter::AssetType::Pdf &&
        type != FileImporter::AssetType::Svg) {
        double boxW = canvasW * kFitFraction;
        double boxH = canvasH * kFitFraction;
        double fit = std::min({boxW / object.width, boxH / object.height, 1.0});
        object.scaledWidth = object.width * fit;
        object.scaledHeight = object.height * fit;
    }

    // Stagger only the images sharing this page, so each page of a PDF
    // lands in the same spot on its own page
    size_t onPage = static_cast<size_t>(std::count_if(
        note.images.begin(), note.images.end(),
        [page](const PlacedImage& image) { return image.page == page; }));
    double offset = kStagger * static_cast<double>(onPage % 5);
    object.x = (canvasW - object.scaledWidth) / 2 + offset;
    object.y = (canvasH - object.scaledHeight) / 2 + offset;
}

bool ImportController::Import(const std::string& noteId,
                              const std::string& path, const ScreenRect& canvas,
                              const PageTarget& pages) {
    FileImporter::AssetType type = TypeFromPath(path);
    if (type == FileImporter::AssetType::Other) {
        message =
            "Can't import " + FileName(path) + " (PNG, JPEG, PDF and SVG only)";
        return false;
    }

    NoteImages& note = Note(noteId);
    const size_t assetCount = note.importer.assets().size();
    const size_t imagesBefore = note.images.size();
    const uint64_t importId = note.nextImportId;
    uint32_t pageTotal = 1;
    int pagesAdded = 0;
    try {
        float canvasW = canvas.width > 0 ? canvas.width : kFallbackWidth;
        float canvasH = canvas.height > 0 ? canvas.height : kFallbackHeight;
        double boxW = canvasW * kFitFraction;
        double boxH = canvasH * kFitFraction;

        note.importer.importAsset(path, type);
        // Opens the PDF, so a bad or locked one fails here, before any
        // page is added
        pageTotal = note.importer.pageCount(assetCount);

        for (uint32_t i = 0; i < pageTotal; i++) {
            // The first page is drawn now so that a PDF that won't draw
            // fails before any page is added. The rest are drawn when
            // their page is shown
            bool drawNow = (i == 0);
            FileImporter::Object object = note.importer.createObject(
                assetCount, 0, 0, boxW, boxH, i, drawNow);

            int page = pages.current;
            if (i > 0 && pages.addPage) {
                page = pages.addPage();
                pagesAdded++;
            }
            Place(object, type, note, page, canvas);

            PlacedImage placed{std::move(object), 0, true};
            placed.page = page;
            placed.pending = !drawNow && type == FileImporter::AssetType::Pdf;
            placed.importId = importId;
            note.images.push_back(std::move(placed));
        }
        note.nextImportId++;
    } catch (const std::exception& error) {
        // Don't keep the bytes of a file that couldn't be used
        note.images.erase(note.images.begin() +
                              static_cast<std::ptrdiff_t>(imagesBefore),
                          note.images.end());
        if (note.importer.assets().size() > assetCount) {
            note.importer.discardLastAsset();
        }
        message = "Could not import " + FileName(path) + ": " + error.what();
        return false;
    }

    if (pageTotal > 1 && pages.addPage) {
        message = "Imported " + FileName(path) + " (" +
                  std::to_string(pageTotal) + " pages, " +
                  std::to_string(pagesAdded) + " new)";
    } else {
        message = "Imported " + FileName(path) + " (Pasted onto canvas)";
    }
    return true;
}

void ImportController::QueueDrop(const std::vector<std::string>& paths) {
    queued.insert(queued.end(), paths.begin(), paths.end());
}

void ImportController::ImportQueued(const std::string& noteId,
                                    const ScreenRect& canvas,
                                    const PageTarget& pages) {
    std::vector<std::string> paths = std::move(queued);
    queued.clear();
    for (const std::string& path : paths) {
        Import(noteId, path, canvas, pages);
    }
}

std::vector<PlacedImage>& ImportController::Images(const std::string& noteId) {
    return Note(noteId).images;
}

void ImportController::RenderPage(const std::string& noteId, int page) {
    auto it = notes.find(noteId);
    if (it == notes.end()) {
        return;
    }
    NoteImages& note = it->second;
    for (PlacedImage& image : note.images) {
        if (image.page != page || !image.pending) {
            continue;
        }
        image.pending = false;
        if (note.importer.refreshBitmap(image.object)) {
            image.stale = true;
        } else {
            image.failed = true;
            message = "Could not draw page " +
                      std::to_string(image.object.pdfPage + 1) + " of the PDF";
        }
    }
}

void ImportController::DeletePage(const std::string& noteId, int page) {
    auto it = notes.find(noteId);
    if (it == notes.end()) {
        return;
    }
    NoteImages& note = it->second;
    for (size_t i = note.images.size(); i-- > 0;) {
        if (note.images[i].page == page) {
            RemoveAt(note, i);
        }
    }
    for (PlacedImage& image : note.images) {
        if (image.page > page) {
            image.page--;
        }
    }
}

bool ImportController::RemoveLast(const std::string& noteId) {
    auto it = notes.find(noteId);
    if (it == notes.end() || it->second.images.empty()) {
        return false;
    }
    NoteImages& note = it->second;
    // Everything the last import added, so a whole PDF goes at once
    uint64_t last = note.images.back().importId;
    for (size_t i = note.images.size(); i-- > 0;) {
        if (note.images[i].importId == last) {
            RemoveAt(note, i);
        }
    }
    return true;
}

bool ImportController::RemoveAt(NoteImages& note, size_t index) {
    if (index >= note.images.size()) {
        return false;
    }
    if (note.images[index].texture != 0) {
        released.push_back(note.images[index].texture);
    }
    note.images.erase(note.images.begin() + static_cast<std::ptrdiff_t>(index));
    // Keep the selection on the same image, or drop it if that was removed
    if (note.selected == static_cast<int>(index)) {
        note.selected = -1;
    } else if (note.selected > static_cast<int>(index)) {
        note.selected--;
    }
    message.clear();
    return true;
}

int ImportController::HitTest(const std::string& noteId, int page, double x,
                              double y) {
    NoteImages& note = Note(noteId);
    int best = -1;
    for (size_t i = 0; i < note.images.size(); i++) {
        if (note.images[i].page != page) {
            continue;
        }
        const FileImporter::Object& o = note.images[i].object;
        // Put the point in the image's own unrotated frame, around its middle
        double dx = x - (o.x + o.scaledWidth / 2);
        double dy = y - (o.y + o.scaledHeight / 2);
        double radians = -o.rotation * 3.14159265358979 / 180.0;
        double c = std::cos(radians), s = std::sin(radians);
        double lx = dx * c - dy * s;
        double ly = dx * s + dy * c;
        if (std::abs(lx) > o.scaledWidth / 2 ||
            std::abs(ly) > o.scaledHeight / 2) {
            continue;
        }
        if (best < 0 || o.zLevel >= note.images[best].object.zLevel) {
            best = static_cast<int>(i);
        }
    }
    return best;
}

bool ImportController::Select(const std::string& noteId, int page, double x,
                              double y) {
    NoteImages& note = Note(noteId);
    note.selected = HitTest(noteId, page, x, y);
    if (note.selected < 0) {
        return false;
    }
    // Bring it to the front of its page
    uint64_t top = 0;
    for (const PlacedImage& image : note.images) {
        top = std::max(top, image.object.zLevel);
    }
    note.importer.setZLevel(note.images[note.selected].object, top + 1);
    return true;
}

void ImportController::ClearSelection(const std::string& noteId) {
    Note(noteId).selected = -1;
}

int ImportController::SelectedIndex(const std::string& noteId, int page) {
    NoteImages& note = Note(noteId);
    if (note.selected < 0 || note.images[note.selected].page != page) {
        return -1;
    }
    return note.selected;
}

bool ImportController::MoveSelected(const std::string& noteId, int page,
                                    double dx, double dy) {
    NoteImages& note = Note(noteId);
    if (SelectedIndex(noteId, page) < 0) {
        return false;
    }
    return note.importer.moveObject(note.images[note.selected].object, dx, dy);
}

bool ImportController::RemoveSelected(const std::string& noteId, int page) {
    NoteImages& note = Note(noteId);
    return SelectedIndex(noteId, page) >= 0 &&
           RemoveAt(note, static_cast<size_t>(note.selected));
}

void ImportController::SetCanvasScale(double pixelsPerUnit) {
    if (pixelsPerUnit == scale) {
        return;
    }
    scale = pixelsPerUnit;
    for (auto& [id, note] : notes) {
        if (!note.importer.setCanvasScale(scale)) {
            continue;
        }
        for (PlacedImage& image : note.images) {
            // Pages not drawn yet will use the new scale when they are
            if (image.pending || image.failed) {
                continue;
            }
            // Only PDFs and SVGs change, and they report whether they did
            size_t before =
                image.object.bitmap.width * image.object.bitmap.height;
            if (note.importer.refreshBitmap(image.object) &&
                before !=
                    image.object.bitmap.width * image.object.bitmap.height) {
                image.stale = true;
            }
        }
    }
}

std::vector<uint32_t> ImportController::TakeReleasedTextures() {
    std::vector<uint32_t> out = std::move(released);
    released.clear();
    return out;
}

void ImportController::RenameNote(const std::string& from,
                                  const std::string& to) {
    auto node = notes.extract(from);
    if (!node.empty()) {
        node.key() = to;
        notes.insert(std::move(node));
    }
}

void ImportController::Cancel() {
    queued.clear();
    message.clear();
}
