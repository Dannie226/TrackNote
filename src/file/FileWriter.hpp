#pragma once

#include <fstream>

#include "./FileUtils.hpp"

class FileWriter {
public:
  FileWriter(const std::string &filename);
  ~FileWriter();

  /*
   * Adds the metadata segment to the file information
   * If this overload is called multiple times, an
   * exception gets throw
   */
  void AddSegment(const MetadataSegment &metadata);

  /*
   * Adds an indexing section to the file information
   * If this overload is called multiple times, an
   * exception gets thrown
   */
  void AddSegment(const IndexingSegment &indexing);

  /*
   * Adds an asset into the file information
   */
  void AddAsset(const std::string &assetName, void *assetData,
                size_t assetLength);

  /*
   * Compiles all the file information into
   * the output file, and writes it to disk
   * The output file is going to be in the
   * TrackNote format
   */
  void WriteFile();

private:
  std::fstream tmpFile;
  std::string filename;
  uint32_t flags;
};
