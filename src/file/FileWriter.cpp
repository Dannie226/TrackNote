#include "./FileWriter.hpp"
#include "FileUtils.hpp"
#include <cstdlib>
#include <deque>
#include <fstream>
#include <ios>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

FileWriter::FileWriter(const std::string& filename)
    : tmpFile(filename + ".tmp", std::ios_base::binary | std::ios_base::trunc |
                                     std::ios_base::in | std::ios_base::out),
      filename(filename), writtenUndoTree(false) {}

FileWriter::~FileWriter() { WriteFile(); }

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

std::optional<std::ostream::pos_type> WriteAction(std::ostream& output,
                                                  const Action& action) {
    switch (action.data.index()) {
    case 0:
        write_u16(output, 0x0000);
        write_u64(output, 0);
        return std::nullopt;

    case 1: {
        write_u16(output, 0x0001);
        write_u64(output, action.itemId);
        auto off = output.tellp();

        const StrokeData& d = std::get<StrokeData>(action.data);

        write_u64(output, 0);
        write_u64(output, d.points.size());
        write_f64(output, d.strokeWidth);
        write_color(output, d.strokeColor);

        return std::optional(off);
    }

    case 2: {
        write_u16(output, 0x0002);
        write_u64(output, action.itemId);

        const BoxData& d = std::get<BoxData>(action.data);
        write_vec2(output, d.position);
        write_vec2(output, d.size);

        return std::nullopt;
    }

    case 3: {
        write_u16(output, 0x0003);
        write_u64(output, action.itemId);

        const EllipseData& d = std::get<EllipseData>(action.data);
        write_vec2(output, d.position);
        write_vec2(output, d.size);

        return std::nullopt;
    }

    case 4: {
        write_u16(output, 0x0004);
        write_u64(output, action.itemId);

        const MoveData& d = std::get<MoveData>(action.data);
        write_vec2(output, d.positionDelta);

        return std::nullopt;
    }

    case 5: {
        write_u16(output, 0x0005);
        write_u64(output, action.itemId);

        const ResizeData& d = std::get<ResizeData>(action.data);
        write_vec2(output, d.sizeDelta);

        return std::nullopt;
    }

    case 6: {
        write_u16(output, 0x0006);
        write_u64(output, action.itemId);

        const RecolorData& d = std::get<RecolorData>(action.data);
        write_color(output, d.previous);
        write_color(output, d.current);

        return std::nullopt;
    }

    case 7: {
        write_u16(output, 0x0007);
        write_u64(output, 0);

        const GroupData& d = std::get<GroupData>(action.data);

        write_u64(output, d.actions.size());

        for (auto& a : d.actions) {
            WriteAction(output, action);
        }

        return std::nullopt;
    }

    default:
        return std::nullopt;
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

    std::deque<TreeData> nodes;

    std::vector<Vector2> points;

    write_u32(tmpFile, TREE_MAGIC);

    {
        SizeWriter w(tmpFile);

        auto bufferStart = w.start;
        bufferStart += 8;

        nodes.emplace_back(TreeData{tree.GetRoot(), std::nullopt});

        while (!nodes.empty()) {
            auto data = nodes.front();
            nodes.pop_front();

            auto cur = tmpFile.tellp();

            if (data.offsetPos) {
                tmpFile.seekp(*data.offsetPos);

                write_u64(tmpFile, cur - bufferStart);

                tmpFile.seekp(cur);
            }

            auto off = WriteAction(tmpFile, *(data.node->action));

            if (off) {
                auto cur = tmpFile.tellp();
                tmpFile.seekp(*off);

                write_u64(tmpFile, points.size() * 16);

                tmpFile.seekp(cur);

                const StrokeData& d =
                    std::get<StrokeData>(data.node->action->data);

                points.insert(points.end(), d.points.begin(), d.points.end());
            }

            write_u64(tmpFile, data.node->nextAction);
            write_u64(tmpFile, data.node->redoIndex);
            write_u64(tmpFile, data.node->children.size());

            for (auto c : data.node->children) {
                nodes.emplace_back(
                    TreeData{std::move(c), std::optional(tmpFile.tellp())});

                write_u64(tmpFile, 0);
            }
        }
    }

    write_u32(tmpFile, ASSET_MAGIC);

    {
        SizeWriter w(tmpFile);

        write_u64(tmpFile, 20);
        write_buffer(tmpFile, "TrackNote_StrokeData", 20);
        write_u16(tmpFile, 0);
        write_u64(tmpFile, points.size());
        write_buffer(tmpFile, points.data(), points.size() * 16);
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

void stream_copy_n(std::istream& input, std::ostream& output, uint64_t count) {
    constexpr size_t MAX_BUFFER_SIZE = 64 * 1024 * 1024;
    constexpr size_t START_SIZE = 1 * 1024;

    std::vector<char> buf;
    buf.reserve(START_SIZE);

    size_t cap;
    while ((cap = buf.capacity()) < count) {
        input.read(buf.data(), cap);
        output.write(buf.data(), cap);

        count -= cap;

        if (count > buf.capacity() && cap < MAX_BUFFER_SIZE) {
            buf.reserve(cap * 2);
        }
    }

    input.read(buf.data(), count);
    output.write(buf.data(), count);
}

void FileWriter::WriteFile() {
    if (!tmpFile.is_open()) {
        return;
    }

    std::ofstream noteFile(filename);

    std::multimap<uint32_t, std::istream::pos_type> offsets;
    std::unordered_map<uint32_t, std::ostream::pos_type> dirs;

    tmpFile.seekg(0, std::ios_base::beg);

    while (!tmpFile.eof()) {
        uint32_t magic = 0;
        uint64_t len = 0;

        read_u32(tmpFile, magic);
        offsets.emplace(magic, tmpFile.tellg());

        read_u64(tmpFile, len);

        dirs.emplace(magic, 0);

        tmpFile.seekg(len, std::ios_base::cur);
    }

    write_u32(noteFile, FILE_MAGIC);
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

                tmpFile.seekg(tOff);
                read_u64(tmpFile, len);

                stream_copy_n(tmpFile, noteFile, len);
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

            tmpFile.seekg(tOff);
            read_u64(tmpFile, len);

            stream_copy_n(tmpFile, noteFile, len);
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

                tmpFile.seekg(tOff);
                read_u64(tmpFile, len);
                stream_copy_n(tmpFile, noteFile, len);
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

            auto assetCountPos = noteFile.tellp();

            write_u64(noteFile, 0);

            auto [begin, end] = offsets.equal_range(ASSET_MAGIC);

            size_t numAssets = 0;

            std::unordered_map<std::string, AssetInfo> assets;
            std::stringstream ss;

            for (auto i = begin; i != end; ++i) {
                ss.seekp(0, std::ios_base::beg);

                auto tOff = (*i).second;
                size_t nameLen = 0;

                tOff += 8;

                tmpFile.seekg(tOff);
                read_u64(tmpFile, nameLen);

                stream_copy_n(tmpFile, ss, nameLen);

                uint16_t assetType = 0;
                uint64_t assetLen = 0;

                read_u16(tmpFile, assetType);
                read_u64(tmpFile, assetLen);

                auto aOff = tmpFile.tellg();

                assets.emplace(ss.str(), AssetInfo{
                                             .type = assetType,
                                             .assetLength = assetLen,
                                             .assetPos = aOff,
                                             .outputPos = 0,
                                         });
            }

            for (auto& p : assets) {
                write_u64(noteFile, p.first.size());
                write_buffer(noteFile, p.first.data(), p.first.size());
                write_u16(noteFile, p.second.type);
                write_u64(noteFile, p.second.assetLength);

                p.second.outputPos = noteFile.tellp();
                write_u64(noteFile, 0);
            }

            for (auto& p : assets) {
                auto cur = noteFile.tellp();

                uint64_t offset = cur;
                offset -= w.start;
                offset += 8;

                noteFile.seekp(p.second.outputPos);
                write_u64(noteFile, offset);

                noteFile.seekp(cur);

                tmpFile.seekg(p.second.assetPos);

                stream_copy_n(tmpFile, noteFile, p.second.assetLength);
            }
        }

        tmpFile.close();
    }
}
