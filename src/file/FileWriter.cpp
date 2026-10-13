#include "./FileWriter.hpp"
#include "FileUtils.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <ios>
#include <map>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

FileWriter::FileWriter(const std::string &filename)
    : tmpFile(filename + ".tmp", std::ios_base::binary | std::ios_base::trunc |
                                     std::ios_base::in | std::ios_base::out),
      filename(filename) {}

FileWriter::~FileWriter() { WriteFile(); }

struct SizeWriter {
  SizeWriter(std::ostream &output) : output(output), start(output.tellp()) {
    write_u64(output, 0);
  }

  ~SizeWriter() {
    std::ostream::pos_type end = output.tellp();
    uint64_t size = end - start - 8;

    output.seekp(start);
    write_u64(output, size);
    output.seekp(end);
  }

  std::ostream &output;
  std::ostream::pos_type start;
};

void FileWriter::AddSegment(const MetadataSegment &metadata) {
  if (!tmpFile.is_open()) {
    throw std::logic_error(
        "Adding metadata segment after file has been written");
  }

  write_u32(tmpFile, METADATA_MAGIC);
  write_u64(tmpFile, metadata.metadata.size());
  write_buffer(tmpFile, metadata.metadata.data(), metadata.metadata.size());
}

void FileWriter::AddSegment(const IndexingSegment &indexing) {
  if (!tmpFile.is_open()) {
    throw std::logic_error(
        "Adding indexing segment after file has been written");
  }

  write_u32(tmpFile, INDEX_MAGIC);
  {
    SizeWriter w(tmpFile);

    for (const auto &i : indexing.indexingInfo) {
      write_u64(tmpFile, i.indexString.size());
      write_u8(tmpFile, i.tag);
      write_buffer(tmpFile, i.indexString.data(), i.indexString.size());
    }
  }
}

void FileWriter::AddAsset(const std::string &assetName, uint16_t assetType,
                          void *assetData, size_t assetLength) {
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

void stream_copy_n(std::istream &input, std::ostream &output, uint64_t count) {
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

        assets.emplace(ss.str(), AssetInfo{.type = assetType,
                                           .assetLength = assetLen,
                                           .assetPos = aOff,
                                           .outputPos = 0});
      }

      for (auto &p : assets) {
        write_u64(noteFile, p.first.size());
        write_buffer(noteFile, p.first.data(), p.first.size());
        write_u16(noteFile, p.second.type);
        write_u64(noteFile, p.second.assetLength);

        p.second.outputPos = noteFile.tellp();
        write_u64(noteFile, 0);
      }

      for (auto &p : assets) {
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
