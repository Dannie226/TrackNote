#pragma once

#include "files/import/FileImporter.hpp"

#include <cstdint>

/*
 * Uploads an RGBA bitmap to OpenGL and returns the texture, or 0 if
 * the bitmap is empty. Pass the old texture to replace it
 */
uint32_t UploadTexture(const FileImporter::Bitmap& bitmap, uint32_t old = 0);

void DeleteTexture(uint32_t texture);

/*
 * Draws an SVG file into a width x height texture. Returns 0 if the file
 * can't be read or parsed. `whiteInk` turns its black parts white, for
 * logos on a dark background
 */
uint32_t LoadSvgTexture(const std::filesystem::path& path, int width,
                        int height, bool whiteInk = false);
