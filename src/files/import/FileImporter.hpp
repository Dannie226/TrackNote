#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

// Turn each file into a bitmap

class FileImporter {
public:
    struct Bitmap {
        size_t width = 0;
        size_t height = 0;
        std::vector<uint8_t> pixels; // RGBA8, row-major
    };

    enum class AssetType : uint16_t {
        StrokeData = 0, // reserved for the special "TrackNote_StrokeData" asset
        Png = 1,
        Jpeg = 2,
        Gif = 3,
        Pdf = 4,
        Svg = 7,
        Other = 255
    };

    struct Asset {
        uint64_t name_length = 0;
        std::string name; // UTF-8 bytes (std::u8string needs C++20)
        uint16_t type = static_cast<uint16_t>(AssetType::Other);
        uint64_t offset =
            0; // in memory: into the asset data buffer (blob_). On disk the
               // spec stores it relative to the segment data buffer;
               // writeAssetSegment/readAssetSegment convert.
        uint64_t length = 0;
    };

    struct Object {
        Bitmap bitmap;
        double x = 0;
        double y = 0;
        double width = 0; // native bitmap size
        double height = 0;
        double rotation = 0;    // degrees
        double scaledWidth = 0; // size on canvas
        double scaledHeight = 0;
        uint64_t zLevel = 0; // Determines what goes on top
        uint64_t assetId =
            UINT64_MAX;       // source asset, used to re-render PDF/SVG
        uint32_t pdfPage = 0; // which page of a PDF asset this shows (0-based)
    };

    // Reads the file, appends its bytes to the internal blob, registers
    // and returns the Asset. Asset id == index in assets().
    Asset importAsset(const std::filesystem::path& path, AssetType type);
    bool removeAsset(std::vector<Asset>& assets, uint64_t assetId);
    // Undoes the last importAsset, including its bytes in the blob. For when
    // the file turned out not to decode. False if there are no assets.
    bool discardLastAsset();

    // Pixels per canvas unit. PDFs/SVGs are rasterized at
    // (width * scale) x (height * scale) pixels so they stay sharp at the size
    // they are drawn. PNG/JPEG/GIF are not resampled. Default 1.0.
    bool setCanvasScale(double pixelsPerUnit);
    double canvasScale() const { return canvasScale_; }

    // Decodes assets()[assetId] into a bitmap. Throws on bad id / decode
    // failure. x, y = position; width, height = on-canvas (scaled) size. PDF
    // (first page) and SVG keep their aspect ratio and are centred inside the
    // width x height box; the bitmap is exactly that box at canvas resolution.
    // pdfPage picks which page of a PDF asset to draw (ignored for other types)
    // With render = false the bitmap is left empty (width/height are still set
    // to the size it will have); call refreshBitmap to draw it later. For
    // PDF/SVG only
    Object createObject(uint64_t assetId, double x, double y, double width,
                        double height, uint32_t pdfPage = 0,
                        bool render = true);

    // How many pages assets()[assetId] has. 1 for anything that isn't a PDF.
    // Throws on a bad id, or if the PDF can't be opened
    uint32_t pageCount(uint64_t assetId) const;
    bool removeObject(std::vector<Object>& objects, uint64_t objectId);

    bool moveObject(Object& object, double dX, double dY);
    // For PDF/SVG objects this re-renders at the new size (false if that fails,
    // in which case the object is left unchanged).
    bool resizeObject(Object& object, double width, double height);
    // Re-renders a PDF/SVG object at its current scaled size and canvas scale
    // (call after setCanvasScale). No-op returning true for raster images.
    bool refreshBitmap(Object& object);
    bool rotateObject(Object& object, double rotation);
    bool setZLevel(Object& object, uint64_t zLevel);

    // TRKA segment (see the TrackNote file format). Both work at the stream's
    // current position, so a file writer can emit the TRKN magic / directory
    // first and record out.tellp() as this segment's offset.
    bool writeAssetSegment(std::ostream& out, const std::vector<Asset>& assets);
    // Stream must be seekable and positioned at the segment's magic number.
    std::optional<std::vector<Asset>> readAssetSegment(std::istream& in);

    const std::vector<Asset>& assets() const { return assets_; }

    // Draws an SVG file into a width x height bitmap, keeping its aspect ratio
    // and centred, for UI icons. empty i f the file cant be read or parsed
    static Bitmap rasterizeSvgFile(const std::filesystem::path& path, int width,
                                   int height);

private:
    Bitmap rasterize(const Asset& asset, double width, double height,
                     uint32_t pdfPage = 0) const;

    double canvasScale_ = 1.0;
    std::vector<Asset> assets_;
    std::vector<uint8_t> blob_;
    uint64_t nextZ_ = 0;
};
