#include "./NoteFile.hpp"
#include "./FileParser.hpp"
#include "./FileWriter.hpp"

#include <sstream>

// The format leaves metadata to the app, so ours starts with its own
// magic ("TNMD") and version
static constexpr uint32_t kMetadataMagic = 0x544E4D44;
static constexpr uint32_t kMetadataVersion = 1;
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

bool WriteNoteFile(const std::string& path, const NoteSummary& note,
                   const UndoTree& tree) {
    std::ostringstream metadata;
    write_u32(metadata, kMetadataMagic);
    write_u32(metadata, kMetadataVersion);
    write_u64(metadata, static_cast<uint64_t>(note.createdAt));
    WriteString(metadata, note.owner.id);
    WriteString(metadata, note.owner.name);
    std::string bytes = metadata.str();

    IndexingSegment index;
    for (const std::string& tag : note.tags) {
        index.indexingInfo.push_back({tag, kTagIndex});
    }

    try {
        FileWriter writer(path);
        writer.AddSegment(MetadataSegment{{bytes.begin(), bytes.end()}});
        writer.AddSegment(index);
        writer.AddSegment(tree);
        writer.WriteFile();
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

bool ReadNoteFile(const std::string& path, NoteSummary& note,
                  UndoTree* tree) {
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
            if (magic == kMetadataMagic && version == kMetadataVersion) {
                uint64_t created = 0;
                read_u64(in, created);
                note.createdAt = static_cast<int64_t>(created);
                note.owner.id = ReadString(in);
                note.owner.name = ReadString(in);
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

        if (tree) {
            parser.ReadSegment(*tree);
        }
    } catch (const std::exception&) {
        return false;
    }
    return true;
}
