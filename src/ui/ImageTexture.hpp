#pragma once

#include "files/import/FileImporter.hpp"

#include <cstdint>

/*
 * Uploads an RGBA bitmap to OpenGL and returns the texture, or 0 if
 * the bitmap is empty. Pass the old texture to replace it
 */
uint32_t UploadTexture(const FileImporter::Bitmap& bitmap, uint32_t old = 0);

void DeleteTexture(uint32_t texture);
