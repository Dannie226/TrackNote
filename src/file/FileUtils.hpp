#pragma once

#include "../math/Color.cpp"
#include "../math/Vector2.cpp"

#include <cstdint>
#include <fstream>
#include <unordered_map>
#include <vector>

/*
 * File Format magic numbers
 * All of these are ascii for TRK and then
 * some character relating to what the magic
 * is
 * These will be written into the files encoded
 * in little endian, so if you open the file
 * in a text editor, you will actually see
 * CKRT, where C is the character associated with
 * the magic
 */

static constexpr uint32_t FILE_MAGIC = 0x54524B4E;
static constexpr uint32_t DIRECTORY_MAGIC = 0x54524B44;
static constexpr uint32_t METADATA_MAGIC = 0x54524B4D;
static constexpr uint32_t INDEX_MAGIC = 0x54524B49;
static constexpr uint32_t TREE_MAGIC = 0x54524B54;
static constexpr uint32_t ASSET_MAGIC = 0x54524B41;

static constexpr uint32_t CURRENT_VERSION = 0x00000001;

/*
 * Writes a uint8_t to a file
 */
void write_u8(std::ostream& f, uint8_t v);

/*
 * Writes a uint16_t to a file encoded in Little
 * Endian
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void write_u16(std::ostream& f, uint16_t v);

/*
 * Writes a uint32_t to a file encoded in Little
 * Endian
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void write_u32(std::ostream& f, uint32_t v);

/*
 * Writes a uint64_t to a file encoded in Little
 * Endian
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void write_u64(std::ostream& f, uint64_t v);

/*
 * Writes a double to a file encoded in Little
 * Endian
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void write_f64(std::ostream& f, double v);

/*
 * Writes a Vector2 to a file encoded in Little
 * Endian, with x first, then y
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void write_vec2(std::ostream& f, Vector2 v);

/*
 * Writes a Color to a file encoded with r first,
 * then g, then b
 */
void write_color(std::ostream& f, Color v);

/*
 * Writes a buffer to a file
 */
void write_buffer(std::ostream& f, const void* p, uint64_t length);

/*
 * Reads a uint8_t from a file
 */
void read_u8(std::istream& f, uint8_t& v);

/*
 * Reads a Little Endian encoded uint16_t from a
 * file
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void read_u16(std::istream& f, uint16_t& v);

/*
 * Reads a Little Endian encoded uint32_t from a
 * file
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void read_u32(std::istream& f, uint32_t& v);

/*
 * Reads a Little Endian encoded uint64_t from a
 * file
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void read_u64(std::istream& f, uint64_t& v);

/*
 * Reads a Little Endian encoded double from a
 * file
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void read_f64(std::istream& f, double& v);

/*
 * Reads a Little Endian encoded Vector2 from a
 * file
 * Does not rely on CPU architecture, so can be
 * used on Big Endian Systems
 */
void read_vec2(std::istream& f, Vector2& v);

/*
 * Reads a Color from a file`
 */
void read_color(std::istream& f, Color& v);

/*
 * Reads a buffer from a file
 */
void read_buffer(std::istream& f, void* p, uint64_t length);

/*
 * Copies count bytes from i to o
 * Does allocate memory in the inside of this function,
 * starts at 1KiB and goes up to 64MiB by doubling the
 * allocation after each read until it either reaches
 * the max or it doesn't need to double anymore to read
 * the rest of the information
 * If istream runs out of data before count elements, then
 * an exception is thrown. This is intended to copy exactly
 * count elements
 */
void stream_copy_n(std::istream& i, std::ostream& o, uint64_t count);

struct SegmentHeader {
    uint32_t magic;
    uint64_t dataLength;
};

struct DirectorySegment {
    std::unordered_map<uint32_t, uint64_t> segmentOffsets;
};

struct MetadataSegment {
    std::vector<uint8_t> metadata;
};

struct IndexingSegment {
    struct IndexInfo {
        std::string indexString;
        uint8_t tag;
    };

    std::vector<IndexInfo> indexingInfo;
};

struct AssetSegment {
    struct AssetInfo {
        uint64_t offset;
        uint64_t length;
    };

    std::unordered_map<std::string, AssetInfo> assets;
};
