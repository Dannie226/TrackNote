#pragma once

#include "../StrokeDrawer.hpp"
#include "../undo/Tree.hpp"
#include "./FileUtils.hpp"

#include <cstdint>
#include <fstream>
#include <string>
#include <unordered_map>

class FileParser {
public:
    /*
     * Creates a file parser with the given file name
     * This parses the directory and part of the assets
     * section (if it exists) for quicker parsing of
     * other calls
     */
    FileParser(const std::string& filename);

    /*
     * Reads the metadata segment of the file.
     * If the segment doesn't exist, then the
     * method does nothing and returns false.
     * Otherwise, it reads the metadata into
     * the given object and returns true.
     * This will first clear out the existing
     * metadata and then read into it.
     */
    bool ReadSegment(MetadataSegment& metadata);

    /*
     * Reads the indexing segment of the file
     * If the segment doesn't exist, then the
     * method does nothing and returns false.
     * Otherwise, it reads the indexing info
     * into the given object and returns true.
     * This will first clear out the existing
     * indexing info vec and then read into it.
     */
    bool ReadSegment(IndexingSegment& indexing);

    /*
     * Reads the tree section into the undo tree
     * If the segment doesn't exist, then the
     * method does nothing and returns false.
     * Otherwise, it reads the undo tree
     * into the given object and returns true.
     * After calling this, the current path of
     * the tree should be traversed to get to the
     * current state.
     */
    bool ReadSegment(UndoTree& tree);

    /*
     * Reads the asset with the given name into the
     * given vector.
     * If an asset with the given name doesn't exist,
     * or the asset segment doesn't exist, false is
     * returned
     * Otherwise, this returns true.
     * This will first clear out the existing
     * data vec and then read into it.
     */
    bool ReadAsset(const std::string& name, std::vector<uint8_t>& data,
                   uint16_t& type);

private:
    struct AssetInfo {
        uint64_t size;
        uint64_t fileOffset;
        uint16_t type;
    };

    std::ifstream noteFile;
    std::unordered_map<uint32_t, uint64_t> directory;
    std::unordered_map<std::string, AssetInfo> assets;
};
