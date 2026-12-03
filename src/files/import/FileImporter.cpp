#include "FileImporter.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <istream>
#include <iterator>
#include <memory>
#include <ostream>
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

// PDF rendering via PDFium (BSD-3-Clause / Apache-2.0):
// https://pdfium.googlesource.com/pdfium/ Define FILEIMPORTER_WITH_PDF and link
// PDFium to enable it; otherwise PDF assets throw in createObject.
#ifdef FILEIMPORTER_WITH_PDF
#include <fpdfview.h>
#include <mutex>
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

const std::string kStrokeDataName = "TrackNote_StrokeData";

// path::u8string() is a std::string in C++17 and a std::u8string in C++20;
// copying through the iterators gives UTF-8 bytes in a std::string for both
std::string Utf8(const std::filesystem::path& p) {
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}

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
    if (!in)
        return false;
    v = 0;
    for (size_t i = sizeof(T); i-- > 0;)
        v = static_cast<T>((v << 8) | buf[i]);
    return true;
}

std::optional<uint64_t> remainingBytes(std::istream& in) {
    const auto pos = in.tellg();
    if (pos < 0)
        return std::nullopt;
    in.seekg(0, std::ios::end);
    const auto end = in.tellg();
    in.seekg(pos);
    if (end < 0 || !in)
        return std::nullopt;
    return static_cast<uint64_t>(end - pos);
}

} // namespace

FileImporter::Asset FileImporter::importAsset(const std::filesystem::path& path,
                                              AssetType type) {
    if (Utf8(path.filename()) == kStrokeDataName)
        throw std::invalid_argument(
            "importAsset: \"TrackNote_StrokeData\" is a reserved name");

    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("importAsset: cannot open " + path.string());

    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());

    Asset asset;
    asset.name = Utf8(path.filename());
    asset.name_length = asset.name.size();
    asset.type = static_cast<uint16_t>(type);
    asset.offset = blob_.size();
    asset.length = data.size();

    blob_.insert(blob_.end(), data.begin(), data.end());
    assets_.push_back(asset);
    return asset;
}

bool FileImporter::removeAsset(std::vector<Asset>& assets, uint64_t assetId) {
    if (assetId >= assets.size())
        return false;
    assets.erase(assets.begin() + static_cast<std::ptrdiff_t>(assetId));
    // Note: blob bytes are not compacted; offsets of other assets stay valid.
    return true;
}

bool FileImporter::discardLastAsset() {
    if (assets_.empty())
        return false;
    const Asset& last = assets_.back();
    // Only the newest asset sits at the end of the blob, so it can be cut off
    if (last.offset + last.length == blob_.size())
        blob_.resize(static_cast<size_t>(last.offset));
    assets_.pop_back();
    return true;
}

bool FileImporter::setCanvasScale(double pixelsPerUnit) {
    if (!(pixelsPerUnit > 0) || !std::isfinite(pixelsPerUnit))
        return false;
    canvasScale_ = pixelsPerUnit;
    return true;
}

FileImporter::Bitmap FileImporter::rasterize(const Asset& asset, double width,
                                             double height,
                                             uint32_t pdfPage) const {
    if (asset.offset > blob_.size() ||
        asset.length > blob_.size() - asset.offset)
        throw std::runtime_error("rasterize: asset data out of range");
    const uint8_t* data = blob_.data() + asset.offset;
    const auto type = static_cast<AssetType>(asset.type);

    Bitmap bmp;

    if (type == AssetType::Png || type == AssetType::Jpeg ||
        type == AssetType::Gif) {
        int w = 0, h = 0, channels = 0;
        unsigned char* px = stbi_load_from_memory(
            data, static_cast<int>(asset.length), &w, &h, &channels, 4);
        if (!px)
            throw std::runtime_error(std::string("rasterize: decode failed: ") +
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
    const int64_t ph =
        std::max<int64_t>(1, std::llround(height * canvasScale_));
    if (pw > kMaxBitmapDim || ph > kMaxBitmapDim || pw * ph > kMaxBitmapPixels)
        throw std::runtime_error("rasterize: requested bitmap is too large");

    bmp.width = static_cast<size_t>(pw);
    bmp.height = static_cast<size_t>(ph);
    bmp.pixels.assign(static_cast<size_t>(pw * ph) * 4, 0); // transparent

    /* TODO: Many embedded elements are dropped from raster
     * This includes embedded images (such as pngs) and text
     * Normal svg raster works however
     */
    if (type == AssetType::Svg) {
        std::string text(reinterpret_cast<const char*>(data),
                         static_cast<size_t>(asset.length));
        std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> img(
            nsvgParse(text.data(), "px", 96.0f), nsvgDelete);
        if (!img || img->width <= 0 || img->height <= 0)
            throw std::runtime_error("rasterize: invalid SVG");
        std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rast(
            nsvgCreateRasterizer(), nsvgDeleteRasterizer);
        if (!rast)
            throw std::runtime_error("rasterize: SVG rasterizer failed");

        const float s = std::min(static_cast<float>(pw) / img->width,
                                 static_cast<float>(ph) / img->height);
        const float tx = (static_cast<float>(pw) - img->width * s) / 2.0f;
        const float ty = (static_cast<float>(ph) - img->height * s) / 2.0f;
        nsvgRasterize(rast.get(), img.get(), tx, ty, s, bmp.pixels.data(),
                      static_cast<int>(pw), static_cast<int>(ph),
                      static_cast<int>(pw * 4));
        return bmp;
    }

#ifdef FILEIMPORTER_WITH_PDF
    // PDFium has global state and isn't thread safe, so one render at a time
    static std::once_flag initFlag;
    static std::mutex pdfMutex;
    std::call_once(initFlag, [] { FPDF_InitLibrary(); });
    std::lock_guard<std::mutex> lock(pdfMutex);

    // The document only needs the bytes until the end of this function
    FPDF_DOCUMENT doc =
        FPDF_LoadMemDocument(data, static_cast<int>(asset.length), nullptr);
    if (!doc) {
        throw std::runtime_error(FPDF_GetLastError() == FPDF_ERR_PASSWORD
                                     ? "rasterize: PDF is password protected"
                                     : "rasterize: cannot open PDF");
    }
    std::unique_ptr<std::remove_pointer_t<FPDF_DOCUMENT>,
                    decltype(&FPDF_CloseDocument)>
        docGuard(doc, FPDF_CloseDocument);
    const int pageTotal = FPDF_GetPageCount(doc);
    if (pageTotal < 1)
        throw std::runtime_error("rasterize: PDF has no pages");
    if (pdfPage >= static_cast<uint32_t>(pageTotal))
        throw std::runtime_error("rasterize: PDF page out of range");

    FPDF_PAGE page = FPDF_LoadPage(doc, static_cast<int>(pdfPage));
    if (!page)
        throw std::runtime_error("rasterize: cannot read PDF page");
    std::unique_ptr<std::remove_pointer_t<FPDF_PAGE>, decltype(&FPDF_ClosePage)>
        pageGuard(page, FPDF_ClosePage);

    const double pageW = FPDF_GetPageWidthF(page); // PDF points (1/72 in)
    const double pageH = FPDF_GetPageHeightF(page);
    if (!(pageW > 0) || !(pageH > 0))
        throw std::runtime_error("rasterize: empty PDF page");

    // Fit the page inside the pw x ph box, keeping its aspect ratio, centred
    const double s = std::min(pw / pageW, ph / pageH); // pixels per point
    const int rw =
        static_cast<int>(std::clamp<int64_t>(std::llround(pageW * s), 1, pw));
    const int rh =
        static_cast<int>(std::clamp<int64_t>(std::llround(pageH * s), 1, ph));
    const int ox = static_cast<int>((pw - rw) / 2),
              oy = static_cast<int>((ph - rh) / 2);

    FPDF_BITMAP bitmap =
        FPDFBitmap_Create(static_cast<int>(pw), static_cast<int>(ph), 1);
    if (!bitmap)
        throw std::runtime_error("rasterize: PDF render failed");
    std::unique_ptr<std::remove_pointer_t<FPDF_BITMAP>,
                    decltype(&FPDFBitmap_Destroy)>
        bitmapGuard(bitmap, FPDFBitmap_Destroy);

    FPDFBitmap_FillRect(bitmap, 0, 0, static_cast<int>(pw),
                        static_cast<int>(ph), 0x00000000);
    FPDFBitmap_FillRect(bitmap, ox, oy, rw, rh, 0xFFFFFFFF); // white paper
    FPDF_RenderPageBitmap(bitmap, page, ox, oy, rw, rh, 0, FPDF_ANNOT);

    // BGRA -> RGBA
    const uint8_t* src =
        static_cast<const uint8_t*>(FPDFBitmap_GetBuffer(bitmap));
    const size_t stride = static_cast<size_t>(FPDFBitmap_GetStride(bitmap));
    for (int64_t row = 0; row < ph; ++row) {
        const uint8_t* in = src + static_cast<size_t>(row) * stride;
        uint8_t* out = bmp.pixels.data() + static_cast<size_t>(row * pw) * 4;
        for (int64_t col = 0; col < pw; ++col) {
            out[col * 4 + 0] = in[col * 4 + 2];
            out[col * 4 + 1] = in[col * 4 + 1];
            out[col * 4 + 2] = in[col * 4 + 0];
            out[col * 4 + 3] = in[col * 4 + 3];
        }
    }
    return bmp;
#else
    throw std::runtime_error(
        "rasterize: built without PDF support (define FILEIMPORTER_WITH_PDF)");
#endif
}

uint32_t FileImporter::pageCount(uint64_t assetId) const {
    if (assetId >= assets_.size())
        throw std::out_of_range("pageCount: bad assetId");
    const Asset& asset = assets_[assetId];
    if (asset.type != static_cast<uint16_t>(AssetType::Pdf))
        return 1;
#ifdef FILEIMPORTER_WITH_PDF
    if (asset.offset > blob_.size() ||
        asset.length > blob_.size() - asset.offset)
        throw std::runtime_error("pageCount: asset data out of range");
    static std::once_flag initFlag;
    static std::mutex pdfMutex;
    std::call_once(initFlag, [] { FPDF_InitLibrary(); });
    std::lock_guard<std::mutex> lock(pdfMutex);
    FPDF_DOCUMENT doc = FPDF_LoadMemDocument(
        blob_.data() + asset.offset, static_cast<int>(asset.length), nullptr);
    if (!doc) {
        throw std::runtime_error(FPDF_GetLastError() == FPDF_ERR_PASSWORD
                                     ? "PDF is password protected"
                                     : "cannot open PDF");
    }
    int total = FPDF_GetPageCount(doc);
    FPDF_CloseDocument(doc);
    if (total < 1)
        throw std::runtime_error("PDF has no pages");
    return static_cast<uint32_t>(total);
#else
    throw std::runtime_error(
        "built without PDF support (define FILEIMPORTER_WITH_PDF)");
#endif
}

FileImporter::Object FileImporter::createObject(uint64_t assetId, double x,
                                                double y, double width,
                                                double height, uint32_t pdfPage,
                                                bool render) {
    if (assetId >= assets_.size())
        throw std::out_of_range("createObject: bad assetId");
    if (!(width > 0) || !(height > 0) || !std::isfinite(width) ||
        !std::isfinite(height))
        throw std::invalid_argument("createObject: size must be > 0");

    Object obj;
    const bool lazy = !render && isVector(assets_[assetId].type);
    if (!lazy)
        obj.bitmap = rasterize(assets_[assetId], width, height, pdfPage);
    obj.assetId = assetId;
    obj.pdfPage = pdfPage;
    obj.x = x;
    obj.y = y;
    // native bitmap size
    obj.width = lazy ? std::max(1.0, std::round(width * canvasScale_))
                     : static_cast<double>(obj.bitmap.width);
    obj.height = lazy ? std::max(1.0, std::round(height * canvasScale_))
                      : static_cast<double>(obj.bitmap.height);
    obj.scaledWidth = width;
    obj.scaledHeight = height;
    obj.rotation = 0;
    obj.zLevel = nextZ_++; // new objects go on top
    return obj;
}

bool FileImporter::removeObject(std::vector<Object>& objects,
                                uint64_t objectId) {
    if (objectId >= objects.size())
        return false;
    objects.erase(objects.begin() + static_cast<std::ptrdiff_t>(objectId));
    return true;
}

bool FileImporter::moveObject(Object& object, double dX, double dY) {
    if (!std::isfinite(dX) || !std::isfinite(dY))
        return false;
    object.x += dX;
    object.y += dY;
    return true;
}

bool FileImporter::resizeObject(Object& object, double width, double height) {
    if (!(width > 0) || !(height > 0) || !std::isfinite(width) ||
        !std::isfinite(height))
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
    if (object.assetId >= assets_.size() ||
        !isVector(assets_[object.assetId].type))
        return true; // raster image or unknown source: nothing to re-render
    try {
        Bitmap bmp = rasterize(assets_[object.assetId], object.scaledWidth,
                               object.scaledHeight, object.pdfPage);
        object.width = static_cast<double>(bmp.width);
        object.height = static_cast<double>(bmp.height);
        object.bitmap = std::move(bmp);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool FileImporter::rotateObject(Object& object, double rotation) {
    if (!std::isfinite(rotation))
        return false;
    object.rotation = std::fmod(rotation, 360.0);
    if (object.rotation < 0)
        object.rotation += 360.0;
    return true;
}

bool FileImporter::setZLevel(Object& object, uint64_t zLevel) {
    object.zLevel = zLevel;
    if (zLevel >= nextZ_)
        nextZ_ = zLevel + 1;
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
bool FileImporter::writeAssetSegment(std::ostream& out,
                                     const std::vector<Asset>& assets) {
    uint64_t headerSize = kCountSize;
    uint64_t dataSize = 0;
    for (const Asset& a : assets) {
        if (a.offset > blob_.size() || a.length > blob_.size() - a.offset)
            return false;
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
    if (!readLE(in, magic) || magic != kAssetMagic)
        return std::nullopt;
    if (!readLE(in, bufferLength))
        return std::nullopt;

    const auto remaining = remainingBytes(in);
    if (!remaining || bufferLength > *remaining || bufferLength < kCountSize)
        return std::nullopt;

    if (!readLE(in, count))
        return std::nullopt;
    if (count > (bufferLength - kCountSize) / kHeaderFixedSize)
        return std::nullopt;

    std::vector<Asset> assets;
    assets.reserve(static_cast<size_t>(count));
    uint64_t headerSize = kCountSize; // invariant: headerSize <= bufferLength

    for (uint64_t i = 0; i < count; ++i) {
        Asset a;
        if (!readLE(in, a.name_length))
            return std::nullopt;
        const uint64_t room = bufferLength - headerSize;
        if (a.name_length > room || kHeaderFixedSize > room - a.name_length)
            return std::nullopt;
        headerSize += kHeaderFixedSize + a.name_length;

        a.name.resize(static_cast<size_t>(a.name_length));
        in.read(reinterpret_cast<char*>(a.name.data()),
                static_cast<std::streamsize>(a.name_length));
        if (!in || !readLE(in, a.type) || !readLE(in, a.offset) ||
            !readLE(in, a.length))
            return std::nullopt;
        assets.push_back(std::move(a));
    }

    // Each asset must lie entirely inside the data part, after the header
    // block.
    const uint64_t dataSize = bufferLength - headerSize;
    for (Asset& a : assets) {
        if (a.offset < headerSize)
            return std::nullopt;
        const uint64_t rel = a.offset - headerSize;
        if (rel > dataSize || a.length > dataSize - rel)
            return std::nullopt;
        a.offset = rel; // now relative to blob_
    }

    std::vector<uint8_t> blob(static_cast<size_t>(dataSize));
    in.read(reinterpret_cast<char*>(blob.data()),
            static_cast<std::streamsize>(dataSize));
    if (!in)
        return std::nullopt;

    blob_ = std::move(blob);
    assets_ = assets;
    return assets;
}

FileImporter::Bitmap
FileImporter::rasterizeSvgFile(const std::filesystem::path& path, int width,
                               int height) {
    Bitmap bmp;
    std::ifstream file(path, std::ios::binary);
    if (!file || width <= 0 || height <= 0)
        return bmp;
    // nsvgParse edits the text in place, so it gets its own copy
    std::string text((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());

    std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> img(
        nsvgParse(text.data(), "px", 96.0f), nsvgDelete);
    if (!img || img->width <= 0 || img->height <= 0)
        return bmp;
    std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rast(
        nsvgCreateRasterizer(), nsvgDeleteRasterizer);
    if (!rast)
        return bmp;

    const float s = std::min(width / img->width, height / img->height);
    const float tx = (width - img->width * s) / 2.0f;
    const float ty = (height - img->height * s) / 2.0f;
    bmp.width = static_cast<size_t>(width);
    bmp.height = static_cast<size_t>(height);
    bmp.pixels.assign(bmp.width * bmp.height * 4, 0); // transparent
    nsvgRasterize(rast.get(), img.get(), tx, ty, s, bmp.pixels.data(), width,
                  height, width * 4);
    return bmp;
}
