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
                        int height) {
    return UploadTexture(FileImporter::rasterizeSvgFile(path, width, height));
}

void DeleteTexture(uint32_t texture) {
    if (texture != 0) {
        GLuint id = texture;
        glDeleteTextures(1, &id);
    }
}
