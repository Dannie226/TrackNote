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
    FileParser(const std::string& filename);

    void ReadSegment(MetadataSegment& metadata);
    void ReadSegment(IndexingSegment& indexing);
    void ReadSegment(UndoTree& tree, StrokeDrawer& drawer);

    void ReadAsset(const std::string& name, std::vector<uint8_t>& data,
                   uint16_t& type);

private:
    struct AssetInfo {
        uint64_t size;
        std::ifstream::pos_type offset;
        uint16_t type;
    };

    std::ifstream noteFile;
    std::unordered_map<uint32_t, std::istream::pos_type> directory;
    std::unordered_map<std::string, AssetInfo> asset_offsets;
};
