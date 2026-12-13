#pragma once

#include <filesystem>
#include <string>

namespace px {

// Reads the current OpenGL back buffer and writes it as a PNG. The screenshot
// is taken from GPU memory, so occluding windows cannot leak into the image.
bool captureFramebufferToPng(const std::filesystem::path& path, int width, int height,
                             std::string& error);

} // namespace px
