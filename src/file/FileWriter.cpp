#include "./FileWriter.hpp"
#include "FileUtils.hpp"
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <ios>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <variant>

FileWriter::FileWriter(const std::string& filename)
    : tmpFile(filename + ".tmp", std::ios_base::binary | std::ios_base::trunc |
                                     std::ios_base::in | std::ios_base::out),
      filename(filename), writtenUndoTree(false) {}

// A destructor that throws ends the program, so failures are dropped here.
// Call WriteFile to see them
FileWriter::~FileWriter() {
    try {
        WriteFile();
    } catch (const std::exception&) {
    }
}

struct SizeWriter {
    SizeWriter(std::ostream& output) : output(output), start(output.tellp()) {
        write_u64(output, 0);
    }

    ~SizeWriter() {
        std::ostream::pos_type end = output.tellp();
        uint64_t size = end - start - 8;

        output.seekp(start);
        write_u64(output, size);
        output.seekp(end);
    }

    std::ostream& output;
    std::ostream::pos_type start;
};

void FileWriter::AddSegment(const MetadataSegment& metadata) {
    if (!tmpFile.is_open()) {
        throw std::logic_error("Adding metadata segment after file has been "
                               "written");
    }

    write_u32(tmpFile, METADATA_MAGIC);
    write_u64(tmpFile, metadata.metadata.size());
    write_buffer(tmpFile, metadata.metadata.data(), metadata.metadata.size());
}

void FileWriter::AddSegment(const IndexingSegment& indexing) {
    if (!tmpFile.is_open()) {
        throw std::logic_error("Adding indexing segment after file has been "
                               "written");
    }

    write_u32(tmpFile, INDEX_MAGIC);
    {
        SizeWriter w(tmpFile);

        for (const auto& i : indexing.indexingInfo) {
            write_u64(tmpFile, i.indexString.size());
            write_u8(tmpFile, i.tag);
            write_buffer(tmpFile, i.indexString.data(), i.indexString.size());
        }
    }
}

static void WriteTextBox(std::ostream& output, const TextBoxState& box) {
    write_vec2(output, box.position);
    write_f64(output, box.width);
    write_f64(output, box.size);
    write_u8(output, box.fixedWidth);
    write_u64(output, box.text.size());
    write_buffer(output, box.text.data(), box.text.size());
}

void WriteAction(std::ostream& output, const Action& action,
                 const std::vector<Vector2>& strokePoints) {
    switch (action.data.index()) {
    case 0:
        write_u16(output, 0x0000);
        write_u64(output, 0);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);
        return;

    case 1: {
        write_u16(output, 0x0001);
        write_u64(output, action.itemId);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);

        auto off = output.tellp();

        const StrokeData& d = std::get<StrokeData>(action.data);

        write_u64(output, strokePoints.size() * sizeof(Vector2));
        write_u64(output, d.points.size());
        write_f64(output, d.strokeWidth);
        write_color(output, d.strokeColor);
        write_u8(output, (uint8_t)d.strokeType);

        return;
    }

    case 2: {
        write_u16(output, 0x0002);
        write_u64(output, action.itemId);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);

        const BoxData& d = std::get<BoxData>(action.data);
        write_vec2(output, d.position);
        write_vec2(output, d.size);

        return;
    }

    case 3: {
        write_u16(output, 0x0003);
        write_u64(output, action.itemId);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);

        const EllipseData& d = std::get<EllipseData>(action.data);
        write_vec2(output, d.position);
        write_vec2(output, d.size);

        return;
    }

    case 4: {
        write_u16(output, 0x0004);
        write_u64(output, action.itemId);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);

        const MoveData& d = std::get<MoveData>(action.data);
        write_vec2(output, d.positionDelta);

        return;
    }

    case 5: {
        write_u16(output, 0x0005);
        write_u64(output, action.itemId);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);

        const ResizeData& d = std::get<ResizeData>(action.data);
        write_vec2(output, d.sizeDelta);

        return;
    }

    case 6: {
        write_u16(output, 0x0006);
        write_u64(output, action.itemId);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);

        const RecolorData& d = std::get<RecolorData>(action.data);
        write_color(output, d.previous);
        write_color(output, d.current);

        return;
    }

    case 7: {
        write_u16(output, 0x0007);
        write_u64(output, action.itemId);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);
        return;
    }

    case 8: {
        write_u16(output, 0x0008);
        write_u64(output, 0);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);

        const GroupData& d = std::get<GroupData>(action.data);

        write_u64(output, d.actions.size());

        for (auto& a : d.actions) {
            WriteAction(output, a, strokePoints);
        }

        return;
    }

    case 9: {
        write_u16(output, 0x0009);
        write_u64(output, action.itemId);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);

        const ShapeParams& p = std::get<ShapeData>(action.data).params;
        write_u8(output, (uint8_t)p.kind);
        write_vec2(output, Vector2(p.x, p.y));
        write_vec2(output, Vector2(p.width, p.height));
        write_f64(output, p.rotation);
        write_u32(output, p.points);
        write_f64(output, p.innerRatio);
        write_u8(output, (uint8_t)p.direction);
        write_color(output, p.borderColor);
        write_f64(output, p.borderWidth);
        write_u8(output, p.filled);
        write_color(output, p.fillColor);

        return;
    }

    case 10: {
        write_u16(output, 0x000A);
        write_u64(output, action.itemId);
        write_u32(output, action.pageNumber);
        write_u32(output, action.layerNumber);

        const TextBoxData& d = std::get<TextBoxData>(action.data);
        WriteTextBox(output, d.before);
        WriteTextBox(output, d.after);

        return;
    }

    default:
        return;
    }
}

void FileWriter::AddSegment(const UndoTree& tree) {
    struct TreeData {
        SharedRef<UndoTree::Node> node;
        std::optional<std::ostream::pos_type> offsetPos;
    };

    if (!tmpFile.is_open()) {
        throw std::logic_error("Adding undo tree segment after file has been "
                               "written");
    }

    if (writtenUndoTree) {
        throw std::logic_error("Already written undo tree");
    }

    std::ostream& tmp = tmpFile;

    std::deque<TreeData> nodes;

    std::vector<Vector2> points;

    write_u32(tmp, TREE_MAGIC);

    {
        SizeWriter w(tmp);

        auto bufferStart = w.start;
        bufferStart += 8;

        nodes.emplace_back(TreeData{tree.GetRoot(), std::nullopt});

        while (!nodes.empty()) {
            auto data = nodes.front();
            nodes.pop_front();

            auto cur = tmp.tellp();

            if (data.offsetPos) {
                tmp.seekp(*data.offsetPos);

                write_u64(tmp, cur - bufferStart);

                tmp.seekp(cur);
            }

            WriteAction(tmp, *(data.node->action), points);

            if (std::holds_alternative<StrokeData>(data.node->action->data)) {
                const StrokeData& d =
                    std::get<StrokeData>(data.node->action->data);

                points.insert(points.end(), d.points.begin(), d.points.end());
            }

            write_u64(tmp, data.node->nextAction);
            write_u64(tmp, data.node->redoIndex);
            write_u64(tmp, data.node->children.size());

            for (auto c : data.node->children) {
                nodes.emplace_back(
                    TreeData{std::move(c), std::optional(tmp.tellp())});

                write_u64(tmp, 0);
            }
        }
    }

    write_u32(tmp, ASSET_MAGIC);

    {
        SizeWriter w(tmp);

        write_u64(tmp, 20);
        write_buffer(tmp, "TrackNote_StrokeData", 20);
        write_u16(tmp, 0);

        {
            SizeWriter w2(tmp);

            for (auto p : points) {
                write_vec2(tmp, p);
            }
        }
    }

    writtenUndoTree = true;
}

void FileWriter::AddAsset(const std::string& assetName, uint16_t assetType,
                          void* assetData, size_t assetLength) {
    if (!tmpFile.is_open()) {
        throw std::logic_error("Adding asset after file has been written");
    }

    if (assetName == "TrackNote_StrokeData") {
        return;
    }

    write_u32(tmpFile, ASSET_MAGIC);

    {
        SizeWriter w(tmpFile);

        write_u64(tmpFile, assetName.size());
        write_buffer(tmpFile, assetName.data(), assetName.length());
        write_u16(tmpFile, assetType);
        write_u64(tmpFile, assetLength);
        write_buffer(tmpFile, assetData, assetLength);
    }
}

void FileWriter::WriteFile() {
    if (!tmpFile.is_open()) {
        return;
    }

    std::istream& tmp = tmpFile;

    std::ofstream noteFile(filename, std::ios_base::binary);

    std::multimap<uint32_t, std::istream::pos_type> offsets;
    std::unordered_map<uint32_t, std::ostream::pos_type> dirs;

    tmp.seekg(0, std::ios_base::beg);

    while (tmp.peek() != EOF) {
        uint32_t magic = 0;
        uint64_t len = 0;

        read_u32(tmp, magic);
        offsets.emplace(magic, tmp.tellg());

        read_u64(tmp, len);

        dirs.emplace(magic, 0);

        tmp.seekg(len, std::ios_base::cur);
    }

    write_u32(noteFile, FILE_MAGIC);
    write_u32(noteFile, CURRENT_VERSION);
    write_u32(noteFile, DIRECTORY_MAGIC);

    {
        SizeWriter w(noteFile);

        for (auto [k, v] : dirs) {
            write_u32(noteFile, k);

            dirs[k] = noteFile.tellp();

            write_u64(noteFile, 0);
        }
    }

    {
        auto p = dirs.find(METADATA_MAGIC);
        if (p != dirs.end()) {
            auto cur = noteFile.tellp();
            noteFile.seekp((*p).second);
            write_u64(noteFile, cur);
            noteFile.seekp(cur);

            write_u32(noteFile, METADATA_MAGIC);

            SizeWriter w(noteFile);
            auto [begin, end] = offsets.equal_range(METADATA_MAGIC);

            for (auto i = begin; i != end; ++i) {
                auto tOff = (*i).second;
                uint64_t len = 0;

                tmp.seekg(tOff);
                read_u64(tmp, len);

                stream_copy_n(tmp, noteFile, len);
            }
        }
    }

    {
        auto p = dirs.find(TREE_MAGIC);
        if (p != dirs.end()) {
            auto cur = noteFile.tellp();
            noteFile.seekp((*p).second);
            write_u64(noteFile, cur);
            noteFile.seekp(cur);

            write_u32(noteFile, TREE_MAGIC);

            SizeWriter w(noteFile);
            auto [begin, end] = offsets.equal_range(TREE_MAGIC);

            auto tOff = (*begin).second;
            uint64_t len = 0;

            tmp.seekg(tOff);
            read_u64(tmp, len);

            stream_copy_n(tmp, noteFile, len);
        }
    }

    {
        auto p = dirs.find(INDEX_MAGIC);

        if (p != dirs.end()) {
            auto cur = noteFile.tellp();
            noteFile.seekp((*p).second);
            write_u64(noteFile, cur);
            noteFile.seekp(cur);

            write_u32(noteFile, INDEX_MAGIC);

            SizeWriter w(noteFile);

            auto [begin, end] = offsets.equal_range(INDEX_MAGIC);

            for (auto i = begin; i != end; ++i) {
                auto tOff = (*i).second;
                uint64_t len = 0;

                tmp.seekg(tOff);
                read_u64(tmp, len);
                stream_copy_n(tmp, noteFile, len);
            }
        }
    }

    {
        struct AssetInfo {
            uint16_t type;
            uint64_t assetLength;
            std::istream::pos_type assetPos;
            std::ostream::pos_type outputPos;
        };

        auto p = dirs.find(ASSET_MAGIC);

        if (p != dirs.end()) {
            auto cur = noteFile.tellp();
            noteFile.seekp((*p).second);
            write_u64(noteFile, cur);
            noteFile.seekp(cur);

            write_u32(noteFile, ASSET_MAGIC);
            SizeWriter w(noteFile);

            auto [begin, end] = offsets.equal_range(ASSET_MAGIC);

            size_t numAssets = 0;

            std::unordered_map<std::string, AssetInfo> assets;
            std::stringstream ss;

            for (auto i = begin; i != end; ++i) {
                ss.clear();
                ss.str("");

                auto tOff = (*i).second;
                uint64_t nameLen = 0;

                tOff += 8;

                tmp.seekg(tOff);
                read_u64(tmp, nameLen);

                stream_copy_n(tmp, ss, nameLen);

                uint16_t assetType = 0;
                uint64_t assetLen = 0;

                read_u16(tmp, assetType);
                read_u64(tmp, assetLen);

                auto aOff = tmp.tellg();

                assets.emplace(ss.str(), AssetInfo{
                                             .type = assetType,
                                             .assetLength = assetLen,
                                             .assetPos = aOff,
                                             .outputPos = 0,
                                         });
            }

            write_u64(noteFile, assets.size());

            for (auto& p : assets) {
                write_u64(noteFile, p.first.size());
                write_buffer(noteFile, p.first.data(), p.first.size());
                write_u16(noteFile, p.second.type);

                p.second.outputPos = noteFile.tellp();
                write_u64(noteFile, 0);

                write_u64(noteFile, p.second.assetLength);
            }

            for (auto& p : assets) {
                auto cur = noteFile.tellp();

                // Relative to the segment's data, which starts after its
                // length
                uint64_t offset = cur;
                offset -= w.start;
                offset -= 8;

                noteFile.seekp(p.second.outputPos);
                write_u64(noteFile, offset);

                noteFile.seekp(cur);

                tmp.seekg(p.second.assetPos);

                stream_copy_n(tmp, noteFile, p.second.assetLength);
            }
        }
    }
    tmpFile.close();
    std::remove((filename + ".tmp").c_str());
}
