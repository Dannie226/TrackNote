#include "./FileParser.hpp"
#include "./FileUtils.hpp"
#include "undo/Action.hpp"

#include <algorithm>
#include <ios>
#include <queue>
#include <stdexcept>
#include <variant>

FileParser::FileParser(const std::string& filename)
    : noteFile(filename, std::ios_base::binary | std::ios_base::in) {
    uint32_t fileMagic = 0;
    read_u32(noteFile, fileMagic);

    if (fileMagic != FILE_MAGIC) {
        throw std::invalid_argument(
            "Given file does not start with the correct magic");
    }

    uint32_t version = 0;
    read_u32(noteFile, version);

    if (version != CURRENT_VERSION) {
        throw std::invalid_argument("Given file does not match the version");
    }

    uint32_t directoryMagic = 0;
    read_u32(noteFile, directoryMagic);

    if (directoryMagic != DIRECTORY_MAGIC) {
        throw std::invalid_argument("Given file does not have a directory "
                                    "immediately after the file magic");
    }

    uint64_t directoryLength = 0;
    read_u64(noteFile, directoryLength);

    if (directoryLength % 12 != 0) {
        throw std::invalid_argument(
            "File directory segment doesn't have proper directory");
    }

    uint64_t numSegments = directoryLength / 12;

    directory.reserve(numSegments);

    for (uint64_t i = 0; i < numSegments; i++) {
        uint32_t segmentMagic = 0;
        uint32_t testMagic = 0;
        uint64_t segmentOffset = 0;

        read_u32(noteFile, segmentMagic);
        read_u64(noteFile, segmentOffset);

        auto cur = noteFile.tellg();

        noteFile.seekg(segmentOffset, std::ios_base::beg);

        read_u32(noteFile, testMagic);

        if (segmentMagic != testMagic) {
            throw std::invalid_argument(
                "File directory does not point to correct segments");
        }

        noteFile.seekg(cur);

        directory.emplace(segmentMagic, segmentOffset);
    }

    auto assetDir = directory.find(ASSET_MAGIC);

    if (assetDir != directory.end()) {
        auto segOff = (*assetDir).second;
        segOff += 12;

        noteFile.seekg(segOff, std::ios_base::beg);

        uint64_t numAssets = 0;
        read_u64(noteFile, numAssets);
        assets.reserve(numAssets);

        for (uint64_t i = 0; i < numAssets; i++) {

            uint64_t nameLen = 0;
            read_u64(noteFile, nameLen);

            std::string name;
            name.resize(nameLen);

            read_buffer(noteFile, name.data(), nameLen);

            uint16_t assetType = 0;
            uint64_t assetOffset = 0;
            uint64_t assetLength = 0;

            read_u16(noteFile, assetType);
            read_u64(noteFile, assetOffset);
            read_u64(noteFile, assetLength);

            assetOffset += segOff;

            assets.emplace(name, AssetInfo{
                                     .size = assetLength,
                                     .fileOffset = assetOffset,
                                     .type = assetType,
                                 });
        }
    }
}

bool FileParser::ReadSegment(MetadataSegment& metadata) {
    auto m = directory.find(METADATA_MAGIC);

    if (m == directory.end()) {
        return false;
    }

    uint64_t off = (*m).second;
    off += 4;

    noteFile.seekg(off, std::ios_base::beg);

    uint64_t len = 0;

    read_u64(noteFile, len);

    metadata.metadata.clear();
    metadata.metadata.resize(len);
    read_buffer(noteFile, metadata.metadata.data(), len);

    return true;
}

bool FileParser::ReadSegment(IndexingSegment& indexing) {
    auto i = directory.find(INDEX_MAGIC);

    if (i == directory.end()) {
        return false;
    }

    uint64_t off = (*i).second;
    off += 4;

    noteFile.seekg(off, std::ios_base::beg);

    uint64_t len = 0;
    read_u64(noteFile, len);

    indexing.indexingInfo.clear();

    uint64_t offset = 0;

    while (offset < len) {
        uint64_t tagLen = 0;
        uint8_t tagType = 0;
        std::string tag;

        read_u64(noteFile, tagLen);
        offset += 8;
        read_u8(noteFile, tagType);
        offset += 1;

        tag.resize(tagLen);

        read_buffer(noteFile, tag.data(), tagLen);
        offset += tagLen;

        indexing.indexingInfo.push_back({std::move(tag), tagType});
    }

    return true;
}

static void ReadTextBox(std::istream& input, TextBoxState& box) {
    uint8_t fixedWidth = 0;
    uint64_t length = 0;

    read_vec2(input, box.position);
    read_f64(input, box.width);
    read_f64(input, box.size);
    read_u8(input, fixedWidth);
    read_u64(input, length);

    box.fixedWidth = fixedWidth != 0;
    box.text.resize(length);
    read_buffer(input, box.text.data(), length);
}

Action ParseAction(std::istream& input,
                   const std::vector<Vector2>& strokeData) {
    uint16_t actionType = 0;
    uint64_t itemId = 0;

    uint32_t pageNumber = 0;
    uint32_t layerNumber = 0;

    read_u16(input, actionType);
    read_u64(input, itemId);
    read_u32(input, pageNumber);
    read_u32(input, layerNumber);

    switch (actionType) {
    case 0: {
        return Action(0, std::monostate(), pageNumber, layerNumber);
    }

    case 1: {
        uint64_t dataOff = 0;
        uint64_t dataLen = 0;

        StrokeData d;

        read_u64(input, dataOff);
        read_u64(input, dataLen);
        read_f64(input, d.strokeWidth);
        read_color(input, d.strokeColor);
        read_u8(input, *((uint8_t*)(&d.strokeType)));

        if (dataOff % 16 != 0) {
            throw std::runtime_error(
                "Stroke data offset is not a multiple of 16");
        }

        dataOff /= 16;

        if (strokeData.size() <= dataOff) {
            throw std::runtime_error(
                "Stroke data offset is out of bounds of the stroke asset");
        }

        if (strokeData.size() < (dataOff + dataLen)) {
            throw std::runtime_error(
                "Last point in stroke data is out of bounds of stroke asset");
        }

        auto b = strokeData.begin() + dataOff;

        d.points.assign(b, b + dataLen);

        return Action(itemId, std::move(d), pageNumber, layerNumber);
    }

    case 2: {
        BoxData d;

        read_vec2(input, d.position);
        read_vec2(input, d.size);

        return Action(itemId, d, pageNumber, layerNumber);
    }

    case 3: {
        EllipseData d;

        read_vec2(input, d.position);
        read_vec2(input, d.size);

        return Action(itemId, d, pageNumber, layerNumber);
    }

    case 4: {
        MoveData d;

        read_vec2(input, d.positionDelta);

        return Action(itemId, d, pageNumber, layerNumber);
    }

    case 5: {
        ResizeData d;

        read_vec2(input, d.sizeDelta);

        return Action(itemId, d, pageNumber, layerNumber);
    }

    case 6: {
        RecolorData d;

        read_color(input, d.previous);
        read_color(input, d.current);

        return Action(itemId, d, pageNumber, layerNumber);
    }

    case 7: {
        return Action(itemId, DeleteData{}, pageNumber, layerNumber);
    }
    case 8: {
        GroupData d;

        uint64_t numActions = 0;
        read_u64(input, numActions);

        for (size_t i = 0; i < numActions; i++) {
            d.actions.emplace_back(ParseAction(input, strokeData));
        }

        return Action(0, std::move(d), pageNumber, layerNumber);
    }

    case 9: {
        ShapeData d;
        ShapeParams& p = d.params;

        uint8_t kind = 0;
        uint32_t points = 0;
        uint8_t direction = 0;
        uint8_t filled = 0;
        Vector2 position, size;
        double rotation = 0, innerRatio = 0, borderWidth = 0;

        read_u8(input, kind);
        read_vec2(input, position);
        read_vec2(input, size);
        read_f64(input, rotation);
        read_u32(input, points);
        read_f64(input, innerRatio);
        read_u8(input, direction);
        read_color(input, p.borderColor);
        read_f64(input, borderWidth);
        read_u8(input, filled);
        read_color(input, p.fillColor);

        if (kind >= kShapeKindCount) {
            throw std::runtime_error("Unknown shape kind found");
        }

        p.kind = (ShapeKind)kind;
        p.x = position.x;
        p.y = position.y;
        p.width = size.x;
        p.height = size.y;
        p.rotation = rotation;
        p.points = points;
        p.innerRatio = innerRatio;
        p.direction = (ArrowDirection)direction;
        p.borderWidth = borderWidth;
        p.filled = filled != 0;

        return Action(itemId, d, pageNumber, layerNumber);
    }

    case 10: {
        TextBoxData d;
        ReadTextBox(input, d.before);
        ReadTextBox(input, d.after);

        return Action(itemId, std::move(d), pageNumber, layerNumber);
    }

    default:
        throw std::runtime_error("Unknown action type found");
    }
}

bool FileParser::ReadSegment(UndoTree& tree) {
    auto t = directory.find(TREE_MAGIC);

    if (t == directory.end()) {
        return false;
    }

    struct TreeInfo {
        uint64_t fileOffset;
        SharedRef<UndoTree::Node> parent;
    };

    SharedRef<UndoTree::Node> root;
    std::queue<TreeInfo> nodes;
    uint64_t nextItemId = 1;
    auto reserveIds = [&](const auto& reserve, const Action& action) -> void {
        if (action.itemId < (uint64_t{1} << 62))
            nextItemId = std::max(nextItemId, action.itemId + 1);
        if (const auto* group = std::get_if<GroupData>(&action.data))
            for (const auto& child : group->actions)
                reserve(reserve, child);
    };

    std::vector<Vector2> strokeData;
    uint16_t type = 0;

    auto a = assets.find("TrackNote_StrokeData");

    if (a != assets.end()) {
        auto i = (*a).second;

        if (i.size % 16 != 0) {
            throw std::runtime_error(
                "Stroke data asset length is not a multiple of 16");
        }

        i.size /= 16;

        strokeData.reserve(i.size);

        noteFile.seekg(i.fileOffset, std::ios_base::beg);

        for (uint64_t j = 0; j < i.size; j++) {
            Vector2 d;
            read_vec2(noteFile, d);

            strokeData.emplace_back(d);
        }

        type = i.type;

        if (type != 0) {
            throw std::runtime_error(
                "Stroke data did not have the correct type");
        }
    }

    uint64_t bufferOffset = (*t).second + 12;

    nodes.emplace(TreeInfo{bufferOffset, SharedRef<UndoTree::Node>()});

    while (!nodes.empty()) {
        auto [off, par] = nodes.front();
        nodes.pop();

        noteFile.seekg(off, std::ios_base::beg);

        Action a = ParseAction(noteFile, strokeData);
        SharedRef<UndoTree::Node> n =
            MakeShared<UndoTree::Node>(std::move(a), par);
        uint64_t numChildren = 0;

        uint64_t nextAction = 0, redoIndex = 0;
        read_u64(noteFile, nextAction);
        read_u64(noteFile, redoIndex);
        read_u64(noteFile, numChildren);
        n->nextAction = nextAction;
        n->redoIndex = redoIndex;
        // New items must not reuse an id already in the tree
        reserveIds(reserveIds, *n->action);

        n->children.reserve(numChildren);

        if (par) {
            par->children.push_back(n);
        } else {
            root = n;
        }

        for (uint64_t i = 0; i < numChildren; i++) {
            uint64_t off = 0;
            read_u64(noteFile, off);
            nodes.emplace(TreeInfo{off + bufferOffset, n});
        }
    }

    SharedRef<UndoTree::Node> head = root;

    while (true) {
        if (head->nextAction == head->children.size()) {
            break;
        }

        head = head->children[head->nextAction];
    }

    tree.root = root;
    tree.current = head;
    tree.nextItemId = nextItemId;

    return true;
}

bool FileParser::ReadAsset(const std::string& name, std::vector<uint8_t>& data,
                           uint16_t& type) {
    auto a = assets.find(name);

    if (a == assets.end()) {
        return false;
    }

    auto i = (*a).second;

    data.clear();
    data.resize(i.size);

    noteFile.seekg(i.fileOffset, std::ios_base::beg);

    read_buffer(noteFile, data.data(), i.size);

    type = i.type;

    return true;
}
