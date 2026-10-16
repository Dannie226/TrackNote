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

FileImporter::AssetType ImportController::TypeFromPath(const std::string& path) {
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (ext == ".png") return FileImporter::AssetType::Png;
    if (ext == ".jpg" || ext == ".jpeg") return FileImporter::AssetType::Jpeg;
    if (ext == ".gif") return FileImporter::AssetType::Gif;
    if (ext == ".pdf") return FileImporter::AssetType::Pdf;
    if (ext == ".svg") return FileImporter::AssetType::Svg;
    return FileImporter::AssetType::Other;
}

ImportController::NoteImages& ImportController::Note(const std::string& noteId) {
    auto [it, added] = notes.try_emplace(noteId);
    if (added) {
        it->second.importer.setCanvasScale(scale);
    }
    return it->second;
}

bool ImportController::Import(const std::string& noteId, const std::string& path,
                              const ScreenRect& canvas) {
    FileImporter::AssetType type = TypeFromPath(path);
    if (type == FileImporter::AssetType::Other) {
        message = "Can't import " + FileName(path) +
                  " (PNG, JPEG, PDF and SVG only)";
        return false;
    }

    NoteImages& note = Note(noteId);
    size_t assetCount = note.importer.assets().size();
    try {
        float canvasW = canvas.width > 0 ? canvas.width : kFallbackWidth;
        float canvasH = canvas.height > 0 ? canvas.height : kFallbackHeight;
        double boxW = canvasW * kFitFraction;
        double boxH = canvasH * kFitFraction;

        note.importer.importAsset(path, type);
        FileImporter::Object object =
            note.importer.createObject(assetCount, 0, 0, boxW, boxH);

        // PDFs and SVGs are drawn into the box and centred inside it. A
        // bitmap is its own size, so shrink the box to the picture
        if (type != FileImporter::AssetType::Pdf &&
            type != FileImporter::AssetType::Svg) {
            double fit = std::min({boxW / object.width, boxH / object.height, 1.0});
            object.scaledWidth = object.width * fit;
            object.scaledHeight = object.height * fit;
        }

        double offset = kStagger * static_cast<double>(note.images.size() % 5);
        object.x = (canvasW - object.scaledWidth) / 2 + offset;
        object.y = (canvasH - object.scaledHeight) / 2 + offset;

        note.images.push_back({std::move(object), 0, true});
    } catch (const std::exception& error) {
        // Don't keep the bytes of a file that couldn't be used
        if (note.importer.assets().size() > assetCount) {
            note.importer.discardLastAsset();
        }
        message = "Could not import " + FileName(path) + ": " + error.what();
        return false;
    }
    message = "Imported " + FileName(path) + " (Pasted onto canvas)";
    return true;
}

void ImportController::QueueDrop(const std::vector<std::string>& paths) {
    queued.insert(queued.end(), paths.begin(), paths.end());
}

void ImportController::ImportQueued(const std::string& noteId,
                                    const ScreenRect& canvas) {
    std::vector<std::string> paths = std::move(queued);
    queued.clear();
    for (const std::string& path : paths) {
        Import(noteId, path, canvas);
    }
}

std::vector<PlacedImage>& ImportController::Images(const std::string& noteId) {
    return Note(noteId).images;
}

bool ImportController::RemoveLast(const std::string& noteId) {
    auto it = notes.find(noteId);
    if (it == notes.end() || it->second.images.empty()) {
        return false;
    }
    return RemoveAt(it->second, it->second.images.size() - 1);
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

int ImportController::HitTest(const std::string& noteId, double x, double y) {
    NoteImages& note = Note(noteId);
    int best = -1;
    for (size_t i = 0; i < note.images.size(); i++) {
        const FileImporter::Object& o = note.images[i].object;
        // Put the point in the image's own unrotated frame, around its middle
        double dx = x - (o.x + o.scaledWidth / 2);
        double dy = y - (o.y + o.scaledHeight / 2);
        double radians = -o.rotation * 3.14159265358979 / 180.0;
        double c = std::cos(radians), s = std::sin(radians);
        double lx = dx * c - dy * s;
        double ly = dx * s + dy * c;
        if (std::abs(lx) > o.scaledWidth / 2 || std::abs(ly) > o.scaledHeight / 2) {
            continue;
        }
        if (best < 0 || o.zLevel >= note.images[best].object.zLevel) {
            best = static_cast<int>(i);
        }
    }
    return best;
}

bool ImportController::Select(const std::string& noteId, double x, double y) {
    NoteImages& note = Note(noteId);
    note.selected = HitTest(noteId, x, y);
    if (note.selected < 0) {
        return false;
    }
    // Bring it to the front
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

int ImportController::SelectedIndex(const std::string& noteId) {
    return Note(noteId).selected;
}

bool ImportController::MoveSelected(const std::string& noteId, double dx, double dy) {
    NoteImages& note = Note(noteId);
    if (note.selected < 0) {
        return false;
    }
    return note.importer.moveObject(note.images[note.selected].object, dx, dy);
}

bool ImportController::RemoveSelected(const std::string& noteId) {
    NoteImages& note = Note(noteId);
    return note.selected >= 0 && RemoveAt(note, static_cast<size_t>(note.selected));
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
            // Only PDFs and SVGs change, and they report whether they did
            size_t before = image.object.bitmap.width * image.object.bitmap.height;
            if (note.importer.refreshBitmap(image.object) &&
                before != image.object.bitmap.width * image.object.bitmap.height) {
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
