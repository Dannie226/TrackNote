#pragma once

#include <fstream>

#include "../undo/Tree.hpp"
#include "./FileUtils.hpp"

class FileWriter {
public:
    FileWriter(const std::string& filename);
    ~FileWriter();

    /*
     * Adds the metadata segment to the file information
     * If this overload gets called multiple times, all
     * the metadata segments are appended together into
     * one metadata segment
     * Append ordering is in the same order that add segment
     * was called
     * It is recommended to only call this once for better
     * performancedirs
     * Adding a metadata segment after the file is already
     * written throws an exception
     */
    void AddSegment(const MetadataSegment& metadata);

    /*
     * Adds an indexing section to the file information
     * If this overload is called multiple times, all
     * the indexing segments are appended together into
     * one indexing segment.
     * Append ordering is in the same order that add segment
     * was called
     * It is recommended to only call this once for better
     * performance
     * Adding an indexing segment after the file is already
     * written throws an exception
     */
    void AddSegment(const IndexingSegment& indexing);

    /*
     * Adds an undo tree segment to the file information
     * If this overload is called multiple times, an exception
     * is thrown because there is no good way to concactenate
     * two different undo trees
     * Adding an undo tree segment after the file is already
     * written throws an exception
     */
    void AddSegment(const UndoTree& tree);

    /*
     * Adds an asset into the file information
     * Does nothing if asset name is "TrackNote_StrokeData"
     * If multiple assets are written with the same name,
     * only the last asset with that name is going to be
     * added to the output
     * Adding an asset after the file is already written
     * throws an exception
     */
    void AddAsset(const std::string& assetName, uint16_t assetType,
                  void* assetData, size_t assetLength);

    /*
     * Compiles all the file information into
     * the output file, and writes it to disk
     * The output file is going to be in the
     * TrackNote format
     * If write file has already been called, then
     * this is a no-op
     */
    void WriteFile();

private:
    std::fstream tmpFile;
    std::string filename;
    bool writtenUndoTree;
};
