#include "FileImporter.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <fstream>
#include <istream>
#include <ostream>
#include <iterator>
#include <stdexcept>
#include <type_traits>

// Single-header decoder for PNG/JPEG/GIF: https://github.com/nothings/stb
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

// Single-header SVG parser/rasterizer: https://github.com/memononen/nanosvg
#define NANOSVG_IMPLEMENTATION
#include "nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvgrast.h"

// PDF rendering via poppler-cpp (GPL). Define FILEIMPORTER_WITH_PDF and link
// poppler-cpp to enable it; otherwise PDF assets throw in createObject.
#ifdef FILEIMPORTER_WITH_PDF
#include <poppler-document.h>
#include <poppler-image.h>
#include <poppler-page.h>
#include <poppler-page-renderer.h>
#endif

namespace {

constexpr uint32_t kAssetMagic = 0x54524B41; // "TRKA"
constexpr uint64_t kCountSize = 8;
// name_length + type + offset + length (the name bytes come on top of this)
constexpr uint64_t kHeaderFixedSize = 8 + 2 + 8 + 8;
constexpr int64_t kMaxBitmapDim = 16384;
constexpr int64_t kMaxBitmapPixels = int64_t{1} << 27;

bool isVector(uint16_t type) {
    return type == static_cast<uint16_t>(FileImporter::AssetType::Pdf) ||
           type == static_cast<uint16_t>(FileImporter::AssetType::Svg);
}

const std::u8string kStrokeDataName = u8"TrackNote_StrokeData";

template <typename T>
void writeLE(std::ostream& out, T v) {
    static_assert(std::is_unsigned_v<T>);
    char buf[sizeof(T)];
    for (size_t i = 0; i < sizeof(T); ++i) {
        buf[i] = static_cast<char>(v & 0xFF);
        v = static_cast<T>(v >> 8);
    }
    out.write(buf, sizeof(T));
}

template <typename T>
bool readLE(std::istream& in, T& v) {
    static_assert(std::is_unsigned_v<T>);
    unsigned char buf[sizeof(T)];
    in.read(reinterpret_cast<char*>(buf), sizeof(T));
    if (!in) return false;
    v = 0;
    for (size_t i = sizeof(T); i-- > 0;) v = static_cast<T>((v << 8) | buf[i]);
    return true;
}

std::optional<uint64_t> remainingBytes(std::istream& in) {
    const auto pos = in.tellg();
    if (pos < 0) return std::nullopt;
    in.seekg(0, std::ios::end);
    const auto end = in.tellg();
    in.seekg(pos);
    if (end < 0 || !in) return std::nullopt;
    return static_cast<uint64_t>(end - pos);
}

} // namespace

FileImporter::Asset FileImporter::importAsset(const std::filesystem::path& path, AssetType type) {
    if (path.filename().u8string() == kStrokeDataName)
        throw std::invalid_argument("importAsset: \"TrackNote_StrokeData\" is a reserved name");

    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("importAsset: cannot open " + path.string());

    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());

    Asset asset;
    asset.name = path.filename().u8string();
    asset.name_length = asset.name.size();
    asset.type = static_cast<uint16_t>(type);
    asset.offset = blob_.size();
    asset.length = data.size();

    blob_.insert(blob_.end(), data.begin(), data.end());
    assets_.push_back(asset);
    return asset;
}

bool FileImporter::removeAsset(std::vector<Asset>& assets, uint64_t assetId) {
    if (assetId >= assets.size()) return false;
    assets.erase(assets.begin() + static_cast<std::ptrdiff_t>(assetId));
    // Note: blob bytes are not compacted; offsets of other assets stay valid.
    return true;
}

bool FileImporter::setCanvasScale(double pixelsPerUnit) {
    if (!(pixelsPerUnit > 0) || !std::isfinite(pixelsPerUnit)) return false;
    canvasScale_ = pixelsPerUnit;
    return true;
}

FileImporter::Bitmap FileImporter::rasterize(const Asset& asset, double width, double height) const {
    if (asset.offset > blob_.size() || asset.length > blob_.size() - asset.offset)
        throw std::runtime_error("rasterize: asset data out of range");
    const uint8_t* data = blob_.data() + asset.offset;
    const auto type = static_cast<AssetType>(asset.type);

    Bitmap bmp;

    if (type == AssetType::Png || type == AssetType::Jpeg || type == AssetType::Gif) {
        int w = 0, h = 0, channels = 0;
        unsigned char* px = stbi_load_from_memory(data, static_cast<int>(asset.length),
                                                  &w, &h, &channels, 4);
        if (!px) throw std::runtime_error(std::string("rasterize: decode failed: ") +
                                          stbi_failure_reason());
        bmp.width = static_cast<size_t>(w);
        bmp.height = static_cast<size_t>(h);
        bmp.pixels.assign(px, px + static_cast<size_t>(w) * h * 4);
        stbi_image_free(px);
        return bmp;
    }

    if (type != AssetType::Svg && type != AssetType::Pdf)
        throw std::runtime_error("rasterize: unsupported asset type");

    // Vector formats: render at canvas resolution.
    const int64_t pw = std::max<int64_t>(1, std::llround(width * canvasScale_));
    const int64_t ph = std::max<int64_t>(1, std::llround(height * canvasScale_));
    if (pw > kMaxBitmapDim || ph > kMaxBitmapDim || pw * ph > kMaxBitmapPixels)
        throw std::runtime_error("rasterize: requested bitmap is too large");

    bmp.width = static_cast<size_t>(pw);
    bmp.height = static_cast<size_t>(ph);
    bmp.pixels.assign(static_cast<size_t>(pw * ph) * 4, 0); // transparent

    if (type == AssetType::Svg) {
        std::string text(reinterpret_cast<const char*>(data), static_cast<size_t>(asset.length));
        std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> img(
            nsvgParse(text.data(), "px", 96.0f), nsvgDelete);
        if (!img || img->width <= 0 || img->height <= 0)
            throw std::runtime_error("rasterize: invalid SVG");
        std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rast(
            nsvgCreateRasterizer(), nsvgDeleteRasterizer);
        if (!rast) throw std::runtime_error("rasterize: SVG rasterizer failed");

        const float s = std::min(static_cast<float>(pw) / img->width,
                                 static_cast<float>(ph) / img->height);
        const float tx = (static_cast<float>(pw) - img->width * s) / 2.0f;
        const float ty = (static_cast<float>(ph) - img->height * s) / 2.0f;
        nsvgRasterize(rast.get(), img.get(), tx, ty, s, bmp.pixels.data(),
                      static_cast<int>(pw), static_cast<int>(ph), static_cast<int>(pw * 4));
        return bmp;
    }

#ifdef FILEIMPORTER_WITH_PDF
    std::unique_ptr<poppler::document> doc(
        poppler::document::load_from_raw_data(reinterpret_cast<const char*>(data),
                                              static_cast<int>(asset.length)));
    if (!doc || doc->is_locked() || doc->pages() < 1)
        throw std::runtime_error("rasterize: cannot open PDF");
    std::unique_ptr<poppler::page> page(doc->create_page(0));
    if (!page) throw std::runtime_error("rasterize: cannot read PDF page");

    const poppler::rectf box = page->page_rect(); // PDF points (1/72 in)
    if (box.width() <= 0 || box.height() <= 0) throw std::runtime_error("rasterize: empty PDF page");
    const double s = std::min(pw / box.width(), ph / box.height()); // pixels per point

    poppler::page_renderer renderer;
    renderer.set_render_hint(poppler::page_renderer::antialiasing, true);
    renderer.set_render_hint(poppler::page_renderer::text_antialiasing, true);
    poppler::image img = renderer.render_page(page.get(), s * 72.0, s * 72.0);
    if (!img.is_valid() || img.format() != poppler::image::format_argb32)
        throw std::runtime_error("rasterize: PDF render failed");

    // Copy BGRA -> RGBA, centred in the pw x ph bitmap.
    const int64_t ox = (pw - img.width()) / 2, oy = (ph - img.height()) / 2;
    for (int64_t row = 0; row < img.height(); ++row) {
        const int64_t dy = oy + row;
        if (dy < 0 || dy >= ph) continue;
        const uint8_t* src = reinterpret_cast<const uint8_t*>(img.const_data()) +
                             static_cast<size_t>(row) * img.bytes_per_row();
        for (int64_t col = 0; col < img.width(); ++col) {
            const int64_t dx = ox + col;
            if (dx < 0 || dx >= pw) continue;
            uint8_t* dst = bmp.pixels.data() + static_cast<size_t>(dy * pw + dx) * 4;
            dst[0] = src[col * 4 + 2];
            dst[1] = src[col * 4 + 1];
            dst[2] = src[col * 4 + 0];
            dst[3] = src[col * 4 + 3];
        }
    }
    return bmp;
#else
    throw std::runtime_error("rasterize: built without PDF support (define FILEIMPORTER_WITH_PDF)");
#endif
}

FileImporter::Object FileImporter::createObject(uint64_t assetId, double x, double y,
                                                double width, double height) {
    if (assetId >= assets_.size()) throw std::out_of_range("createObject: bad assetId");
    if (!(width > 0) || !(height > 0) || !std::isfinite(width) || !std::isfinite(height))
        throw std::invalid_argument("createObject: size must be > 0");

    Object obj;
    obj.bitmap = rasterize(assets_[assetId], width, height);
    obj.assetId = assetId;
    obj.x = x;
    obj.y = y;
    obj.width = static_cast<double>(obj.bitmap.width);   // native bitmap size
    obj.height = static_cast<double>(obj.bitmap.height);
    obj.scaledWidth = width;
    obj.scaledHeight = height;
    obj.rotation = 0;
    obj.zLevel = nextZ_++; // new objects go on top
    return obj;
}

bool FileImporter::removeObject(std::vector<Object>& objects, uint64_t objectId) {
    if (objectId >= objects.size()) return false;
    objects.erase(objects.begin() + static_cast<std::ptrdiff_t>(objectId));
    return true;
}

bool FileImporter::moveObject(Object& object, double dX, double dY) {
    if (!std::isfinite(dX) || !std::isfinite(dY)) return false;
    object.x += dX;
    object.y += dY;
    return true;
}

bool FileImporter::resizeObject(Object& object, double width, double height) {
    if (!(width > 0) || !(height > 0) || !std::isfinite(width) || !std::isfinite(height))
        return false;
    const double oldW = object.scaledWidth, oldH = object.scaledHeight;
    object.scaledWidth = width;
    object.scaledHeight = height;
    if (!refreshBitmap(object)) {
        object.scaledWidth = oldW;
        object.scaledHeight = oldH;
        return false;
    }
    return true;
}

bool FileImporter::refreshBitmap(Object& object) {
    if (object.assetId >= assets_.size() || !isVector(assets_[object.assetId].type))
        return true; // raster image or unknown source: nothing to re-render
    try {
        Bitmap bmp = rasterize(assets_[object.assetId], object.scaledWidth, object.scaledHeight);
        object.width = static_cast<double>(bmp.width);
        object.height = static_cast<double>(bmp.height);
        object.bitmap = std::move(bmp);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool FileImporter::rotateObject(Object& object, double rotation) {
    if (!std::isfinite(rotation)) return false;
    object.rotation = std::fmod(rotation, 360.0);
    if (object.rotation < 0) object.rotation += 360.0;
    return true;
}

bool FileImporter::setZLevel(Object& object, uint64_t zLevel) {
    object.zLevel = zLevel;
    if (zLevel >= nextZ_) nextZ_ = zLevel + 1;
    return true;
}

// Layout (all little-endian):
//   u32 magic 0x54524B41 | u64 data buffer length | data buffer
// Data buffer:
//   u64 header count | headers | asset data
// Header: u64 name_length | UTF-8 name | u16 type | u64 offset | u64 length
// Offsets are relative to the start of the data buffer and never point into
// the header block. Only the bytes of the given assets are written, so any
// gaps left in blob_ by removeAsset are dropped.
bool FileImporter::writeAssetSegment(std::ostream& out, const std::vector<Asset>& assets) {
    uint64_t headerSize = kCountSize;
    uint64_t dataSize = 0;
    for (const Asset& a : assets) {
        if (a.offset > blob_.size() || a.length > blob_.size() - a.offset) return false;
        headerSize += kHeaderFixedSize + a.name.size();
        dataSize += a.length;
    }

    writeLE<uint32_t>(out, kAssetMagic);
    writeLE<uint64_t>(out, headerSize + dataSize);
    writeLE<uint64_t>(out, assets.size());

    uint64_t next = headerSize;
    for (const Asset& a : assets) {
        writeLE<uint64_t>(out, a.name.size());
        out.write(reinterpret_cast<const char*>(a.name.data()),
                  static_cast<std::streamsize>(a.name.size()));
        writeLE<uint16_t>(out, a.type);
        writeLE<uint64_t>(out, next);
        writeLE<uint64_t>(out, a.length);
        next += a.length;
    }
    for (const Asset& a : assets)
        out.write(reinterpret_cast<const char*>(blob_.data() + a.offset),
                  static_cast<std::streamsize>(a.length));
    return static_cast<bool>(out);
}

std::optional<std::vector<FileImporter::Asset>>
FileImporter::readAssetSegment(std::istream& in) {
    uint32_t magic = 0;
    uint64_t bufferLength = 0, count = 0;
    if (!readLE(in, magic) || magic != kAssetMagic) return std::nullopt;
    if (!readLE(in, bufferLength)) return std::nullopt;

    const auto remaining = remainingBytes(in);
    if (!remaining || bufferLength > *remaining || bufferLength < kCountSize) return std::nullopt;

    if (!readLE(in, count)) return std::nullopt;
    if (count > (bufferLength - kCountSize) / kHeaderFixedSize) return std::nullopt;

    std::vector<Asset> assets;
    assets.reserve(static_cast<size_t>(count));
    uint64_t headerSize = kCountSize; // invariant: headerSize <= bufferLength

    for (uint64_t i = 0; i < count; ++i) {
        Asset a;
        if (!readLE(in, a.name_length)) return std::nullopt;
        const uint64_t room = bufferLength - headerSize;
        if (a.name_length > room || kHeaderFixedSize > room - a.name_length) return std::nullopt;
        headerSize += kHeaderFixedSize + a.name_length;

        a.name.resize(static_cast<size_t>(a.name_length));
        in.read(reinterpret_cast<char*>(a.name.data()),
                static_cast<std::streamsize>(a.name_length));
        if (!in || !readLE(in, a.type) || !readLE(in, a.offset) || !readLE(in, a.length))
            return std::nullopt;
        assets.push_back(std::move(a));
    }

    // Each asset must lie entirely inside the data part, after the header block.
    const uint64_t dataSize = bufferLength - headerSize;
    for (Asset& a : assets) {
        if (a.offset < headerSize) return std::nullopt;
        const uint64_t rel = a.offset - headerSize;
        if (rel > dataSize || a.length > dataSize - rel) return std::nullopt;
        a.offset = rel; // now relative to blob_
    }

    std::vector<uint8_t> blob(static_cast<size_t>(dataSize));
    in.read(reinterpret_cast<char*>(blob.data()), static_cast<std::streamsize>(dataSize));
    if (!in) return std::nullopt;

    blob_ = std::move(blob);
    assets_ = assets;
    return assets;
}
