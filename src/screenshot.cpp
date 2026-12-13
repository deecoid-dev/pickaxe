#include "screenshot.h"

#include "platform.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <GL/gl.h>

#include <cstring>
#include <fstream>
#include <system_error>
#include <vector>

namespace px {
namespace {

void writeToStream(void* context, void* data, int size) {
    auto* stream = static_cast<std::ofstream*>(context);
    stream->write(static_cast<const char*>(data), size);
}

} // namespace

bool captureFramebufferToPng(const std::filesystem::path& path, int width, int height,
                             std::string& error) {
    if (width <= 0 || height <= 0) {
        error = "The window has no drawable area.";
        return false;
    }

    const size_t rowBytes = static_cast<size_t>(width) * 4u;
    std::vector<unsigned char> pixels(rowBytes * static_cast<size_t>(height));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    const GLenum readError = glGetError();
    if (readError != GL_NO_ERROR) {
        error = "OpenGL could not read the framebuffer (error " +
                std::to_string(static_cast<unsigned int>(readError)) + ").";
        return false;
    }

    // OpenGL returns rows bottom-up; PNG expects top-down. OpenGL alpha is not
    // meaningful for window screenshots, so store every pixel as opaque.
    std::vector<unsigned char> flipped(pixels.size());
    for (int y = 0; y < height; ++y) {
        const unsigned char* source =
            pixels.data() + static_cast<size_t>(height - 1 - y) * rowBytes;
        unsigned char* destination = flipped.data() + static_cast<size_t>(y) * rowBytes;
        std::memcpy(destination, source, rowBytes);
        for (int x = 0; x < width; ++x) {
            destination[static_cast<size_t>(x) * 4u + 3u] = 255u;
        }
    }

    std::error_code directoryError;
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), directoryError);
        if (directoryError) {
            error = "Could not create the screenshot folder: " + directoryError.message();
            return false;
        }
    }

    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "Could not open " + pathToUtf8(path) + " for writing.";
        return false;
    }
    const int written = stbi_write_png_to_func(writeToStream, &stream, width, height, 4,
                                               flipped.data(), static_cast<int>(rowBytes));
    stream.close();
    if (written == 0 || !stream) {
        error = "Could not encode the screenshot PNG.";
        return false;
    }
    return true;
}

} // namespace px
