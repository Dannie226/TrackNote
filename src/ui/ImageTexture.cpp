#include <glad/gl.h>

#include "./ImageTexture.hpp"

uint32_t UploadTexture(const FileImporter::Bitmap& bitmap, uint32_t old) {
    DeleteTexture(old);
    if (bitmap.width == 0 || bitmap.height == 0 ||
        bitmap.pixels.size() < bitmap.width * bitmap.height * 4) {
        return 0;
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // Rows are tightly packed, whatever the width
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(bitmap.width),
                 static_cast<GLsizei>(bitmap.height), 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, bitmap.pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}

uint32_t LoadSvgTexture(const std::filesystem::path& path, int width,
                        int height, bool whiteInk) {
    FileImporter::Bitmap bitmap =
        FileImporter::rasterizeSvgFile(path, width, height);
    if (whiteInk) {
        // Only black and near black, so colored parts keep their color.
        // Alpha is left alone, which keeps the edges smooth
        for (size_t i = 0; i + 3 < bitmap.pixels.size(); i += 4) {
            uint8_t* p = &bitmap.pixels[i];
            if (p[0] < 64 && p[1] < 64 && p[2] < 64) {
                p[0] = p[1] = p[2] = 255;
            }
        }
    }
    return UploadTexture(bitmap);
}

void DeleteTexture(uint32_t texture) {
    if (texture != 0) {
        GLuint id = texture;
        glDeleteTextures(1, &id);
    }
}
