#include "./NoteFile.hpp"
#include "./FileParser.hpp"
#include "./FileWriter.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>
#include <stdexcept>

// The format leaves metadata to the app, so ours starts with its own
// magic ("TNMD") and version
static constexpr uint32_t kMetadataMagic = 0x544E4D44;
// Version 2 adds the comments after the owner. Version 1 notes still load
static constexpr uint32_t kMetadataVersion = 2;
static constexpr uint32_t kMetadataVersionNoComments = 1;
static constexpr uint8_t kTagIndex = 0;

static void WriteString(std::ostream& out, const std::string& s) {
    write_u64(out, s.size());
    write_buffer(out, s.data(), s.size());
}

static std::string ReadString(std::istream& in) {
    uint64_t length = 0;
    read_u64(in, length);
    std::string s(length, '\0');
    read_buffer(in, s.data(), length);
    return s;
}

// The background is an asset, so older builds read the note without it
static const std::string kBackgroundAsset = "TrackNote_PageBackground";

static PageBackground ReadBackground(FileParser& parser) {
    std::vector<uint8_t> bytes;
    uint16_t type = 0;
    if (!parser.ReadAsset(kBackgroundAsset, bytes, type) || type != 1 ||
        bytes.size() != 1 || bytes[0] > uint8_t(PageBackground::Dotted)) {
        return PageBackground::Blank;
    }
    return PageBackground(bytes[0]);
}

static void WritePerson(std::ostream& out, const Person& person) {
    WriteString(out, person.id);
    WriteString(out, person.name);
}

static void WriteComments(std::ostream& out,
                          const std::vector<Comment>& comments) {
    write_u64(out, comments.size());
    for (const Comment& comment : comments) {
        write_u64(out, comment.id);
        write_u32(out, static_cast<uint32_t>(comment.page));
        write_f64(out, comment.x);
        write_f64(out, comment.y);
        WritePerson(out, comment.author);
        write_u64(out, static_cast<uint64_t>(comment.createdAt));
        write_u64(out, static_cast<uint64_t>(comment.editedAt));
        WriteString(out, comment.text);
        write_u8(out, comment.resolved ? 1 : 0);
        write_u64(out, static_cast<uint64_t>(comment.resolvedAt));
        WritePerson(out, comment.resolvedBy);
        write_u64(out, comment.replies.size());
        for (const CommentReply& reply : comment.replies) {
            write_u64(out, reply.id);
            WritePerson(out, reply.author);
            write_u64(out, static_cast<uint64_t>(reply.createdAt));
            write_u64(out, static_cast<uint64_t>(reply.editedAt));
            WriteString(out, reply.text);
        }
    }
}

// Reading from a buffer already in memory, so a length can be checked
// against what is left instead of trusting it. A damaged file then
// fails with an exception rather than asking for a huge allocation
struct CommentReader {
    std::istream& in;
    uint64_t size;

    uint64_t Remaining() {
        auto at = in.tellg();
        return at < 0 ? 0 : size - static_cast<uint64_t>(at);
    }

    // Every item takes at least this many bytes, which bounds a count
    uint64_t Count(uint64_t minimumBytes) {
        uint64_t count = 0;
        read_u64(in, count);
        if (count > Remaining() / minimumBytes) {
            throw std::runtime_error("Comment count is larger than the data");
        }
        return count;
    }

    std::string String() {
        uint64_t length = 0;
        read_u64(in, length);
        if (length > Remaining()) {
            throw std::runtime_error("Comment text is longer than the data");
        }
        std::string s(length, '\0');
        read_buffer(in, s.data(), length);
        return s;
    }

    Person ReadPerson() {
        Person person;
        person.id = String();
        person.name = String();
        return person;
    }

    int64_t I64() {
        uint64_t v = 0;
        read_u64(in, v);
        return static_cast<int64_t>(v);
    }
};

static std::vector<Comment> ReadComments(std::istream& in, uint64_t size) {
    CommentReader reader{in, size};
    std::vector<Comment> comments;
    uint64_t count = reader.Count(8);
    comments.reserve(count);
    for (uint64_t i = 0; i < count; i++) {
        Comment comment;
        read_u64(in, comment.id);
        uint32_t page = 0;
        read_u32(in, page);
        comment.page = static_cast<int>(page);
        double x = 0, y = 0;
        read_f64(in, x);
        read_f64(in, y);
        comment.x = static_cast<float>(x);
        comment.y = static_cast<float>(y);
        comment.author = reader.ReadPerson();
        comment.createdAt = reader.I64();
        comment.editedAt = reader.I64();
        comment.text = reader.String();
        uint8_t resolved = 0;
        read_u8(in, resolved);
        comment.resolved = resolved != 0;
        comment.resolvedAt = reader.I64();
        comment.resolvedBy = reader.ReadPerson();
        uint64_t replies = reader.Count(8);
        for (uint64_t r = 0; r < replies; r++) {
            CommentReply reply;
            read_u64(in, reply.id);
            reply.author = reader.ReadPerson();
            reply.createdAt = reader.I64();
            reply.editedAt = reader.I64();
            reply.text = reader.String();
            comment.replies.push_back(std::move(reply));
        }
        comments.push_back(std::move(comment));
    }
    return comments;
}

static std::string WriteLayout(const UndoTree& tree) {
    std::ostringstream out;
    write_u64(out, tree.layout.size());
    for (const auto& page : tree.layout) {
        write_u64(out, page.id);
        write_u64(out, page.layers.size());
        for (const auto& layer : page.layers) {
            write_u64(out, layer.id);
            WriteString(out, layer.name);
            write_u8(out, layer.visible);
            write_u64(out, layer.strokes.size());
            for (auto id : layer.strokes)
                write_u64(out, id);
        }
        write_u64(out, page.textBoxes.size());
        for (auto id : page.textBoxes)
            write_u64(out, id);
    }
    write_u64(out, tree.layoutLocations.size());
    for (const auto& loc : tree.layoutLocations) {
        write_u64(out, loc.id);
        write_u32(out, static_cast<uint32_t>(loc.page + 1));
        write_u32(out, static_cast<uint32_t>(loc.layer + 2));
    }
    return out.str();
}

static void ReadLayout(FileParser& parser, UndoTree& tree) {
    tree.layout.clear();
    tree.layoutLocations.clear();
    std::vector<uint8_t> bytes;
    uint16_t type;
    if (!parser.ReadAsset("TrackNote_CanvasLayout", bytes, type) || type != 1)
        return;
    std::istringstream in(std::string(bytes.begin(), bytes.end()));
    CommentReader reader{in, bytes.size()};
    std::vector<UndoTree::PageLayout> layout;
    auto readIds = [&] {
        std::vector<uint64_t> ids;
        auto count = reader.Count(8);
        for (uint64_t i = 0; i < count; ++i) {
            uint64_t id;
            read_u64(in, id);
            ids.push_back(id);
        }
        return ids;
    };
    auto pages = reader.Count(16);
    if (pages > 10001)
        throw std::runtime_error("Too many pages");
    for (uint64_t i = 0; i < pages; ++i) {
        UndoTree::PageLayout page;
        read_u64(in, page.id);
        auto layers = reader.Count(17);
        if (layers == 0 || layers > 1001)
            throw std::runtime_error("Invalid layers");
        for (uint64_t j = 0; j < layers; ++j) {
            uint64_t id;
            read_u64(in, id);
            auto name = reader.String();
            uint8_t visible;
            read_u8(in, visible);
            page.layers.push_back(
                {std::move(name), visible != 0, readIds(), id});
        }
        page.textBoxes = readIds();
        layout.push_back(std::move(page));
    }
    std::vector<UndoTree::ItemLocation> locations;
    const auto locationCount = reader.Count(16);
    for (uint64_t i = 0; i < locationCount; ++i) {
        uint64_t id;
        uint32_t page, layer;
        read_u64(in, id);
        read_u32(in, page);
        read_u32(in, layer);
        if (page > layout.size() ||
            (page && layer >= layout[page - 1].layers.size() + 2))
            throw std::runtime_error("Invalid canvas item location");
        locations.push_back(
            {id, static_cast<int>(page) - 1, static_cast<int>(layer) - 2});
    }
    tree.layout = std::move(layout);
    tree.layoutLocations = std::move(locations);
}

bool WriteNoteFile(const std::string& path, const NoteSummary& note,
                   const UndoTree& tree, const std::vector<Comment>& comments) {
    std::ostringstream metadata;
    write_u32(metadata, kMetadataMagic);
    write_u32(metadata, kMetadataVersion);
    write_u64(metadata, static_cast<uint64_t>(note.createdAt));
    WriteString(metadata, note.owner.id);
    WriteString(metadata, note.owner.name);
    WriteComments(metadata, comments);
    std::string bytes = metadata.str();

    IndexingSegment index;
    for (const std::string& tag : note.tags) {
        index.indexingInfo.push_back({tag, kTagIndex});
    }

    try {
        FileWriter writer(path);
        uint8_t background = uint8_t(note.background);
        if (note.background != PageBackground::Blank) {
            writer.AddAsset(kBackgroundAsset, 1, &background, 1);
        }
        writer.AddSegment(MetadataSegment{{bytes.begin(), bytes.end()}});
        writer.AddSegment(index);
        writer.AddSegment(tree);
        if (!tree.layout.empty()) {
            auto layout = WriteLayout(tree);
            writer.AddAsset("TrackNote_CanvasLayout", 1, layout.data(),
                            layout.size());
        }
        writer.WriteFile();
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

bool ReadNoteFile(const std::string& path, NoteSummary& note, UndoTree* tree,
                  std::vector<Comment>* comments) {
    try {
        FileParser parser(path);

        MetadataSegment metadata;
        if (parser.ReadSegment(metadata)) {
            const std::vector<uint8_t>& bytes = metadata.metadata;
            std::istringstream in(std::string(bytes.begin(), bytes.end()));
            uint32_t magic = 0, version = 0;
            read_u32(in, magic);
            read_u32(in, version);
            // Another app's metadata, or a newer layout, is left alone
            if (magic == kMetadataMagic &&
                (version == kMetadataVersion ||
                 version == kMetadataVersionNoComments)) {
                uint64_t created = 0;
                read_u64(in, created);
                note.createdAt = static_cast<int64_t>(created);
                note.owner.id = ReadString(in);
                note.owner.name = ReadString(in);
                if (comments && version == kMetadataVersion) {
                    // The strokes are worth loading even if this fails
                    try {
                        *comments = ReadComments(in, bytes.size());
                    } catch (const std::exception&) {
                        comments->clear();
                    }
                }
            }
        }

        IndexingSegment index;
        if (parser.ReadSegment(index)) {
            note.tags.clear();
            for (const auto& entry : index.indexingInfo) {
                if (entry.tag == kTagIndex) {
                    note.tags.push_back(entry.indexString);
                }
            }
        }

        note.background = ReadBackground(parser);

        if (tree) {
            parser.ReadSegment(*tree);
            ReadLayout(parser, *tree);
        }
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

bool ReadNoteBytes(const std::string& bytes, NoteSummary& note, UndoTree* tree,
                   std::vector<Comment>* comments) {
    // The parser reads from a file, so the bytes go in a temporary one
    std::error_code error;
    std::filesystem::path path = std::filesystem::temp_directory_path(error);
    if (error) {
        return false;
    }
    path /= "tracknote-" + std::to_string(std::random_device()()) + ".trkn";
    {
        std::ofstream out(path, std::ios::binary);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            std::filesystem::remove(path, error);
            return false;
        }
    }
    bool read = ReadNoteFile(path.string(), note, tree, comments);
    std::filesystem::remove(path, error);
    return read;
}

bool WriteNoteBytes(const NoteSummary& note, const UndoTree& tree,
                    const std::vector<Comment>& comments, std::string& bytes) {
    // The writer only writes files too
    std::error_code error;
    std::filesystem::path path = std::filesystem::temp_directory_path(error);
    if (error) {
        return false;
    }
    path /= "tracknote-" + std::to_string(std::random_device()()) + ".trkn";
    bool written = WriteNoteFile(path.string(), note, tree, comments);
    if (written) {
        std::ifstream in(path, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
        written = !in.bad();
    }
    std::filesystem::remove(path, error);
    return written;
}
