#include "texture.h"

#include "platform.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <windows.h>
#include <GL/gl.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <system_error>

namespace px {
namespace {

constexpr int kMaxTextureSize = 8192;

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string mapTextureStem(std::string_view value) {
    std::string text = trim(std::string(value));
    if (text.empty()) {
        return {};
    }
    std::replace(text.begin(), text.end(), '\\', '/');
    const size_t slash = text.find_last_of('/');
    if (slash != std::string::npos) {
        text.erase(0, slash + 1);
    }
    const size_t dot = text.find_last_of('.');
    if (dot != std::string::npos && dot > 0) {
        text.erase(dot);
    }
    if (!text.empty() && (text.front() == '{' || text.front() == '*')) {
        text.erase(text.begin());
    }
    return text;
}

bool isAlreadyBare(std::string_view key) {
    return key.empty() || toLowerAscii(key) == "__tb_empty";
}

std::string sanitizeTextureStem(std::string text) {
    std::string result;
    result.reserve(text.size());
    for (char c : text) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (std::isspace(uc) || c == '"' || c == '\'' || c == '\\' || c == '/' || c == ':' ||
            c == '*' || c == '?' || c == '<' || c == '>' || c == '|') {
            result.push_back('_');
        } else {
            result.push_back(c);
        }
    }
    if (result.empty()) {
        result = "texture";
    }
    return result;
}

bool pathParentEquals(const std::filesystem::path& path,
                      const std::filesystem::path& directory) {
    std::error_code ec;
    const auto parent = std::filesystem::weakly_canonical(path.parent_path(), ec);
    const auto target = std::filesystem::weakly_canonical(directory, ec);
    if (ec) {
        return false;
    }
    return parent == target;
}

unsigned int uploadTextureRgba(const unsigned char* pixels, int width, int height,
                               float averageColor[3]) {
    unsigned int texture = 0;
    glGenTextures(1, &texture);
    if (texture == 0) {
        return 0;
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, 0);

    double sumR = 0.0;
    double sumG = 0.0;
    double sumB = 0.0;
    int count = 0;
    const size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
    for (size_t i = 0; i < pixelCount; ++i) {
        const unsigned char alpha = pixels[i * 4 + 3];
        if (alpha < 16) {
            continue;
        }
        sumR += pixels[i * 4 + 0] / 255.0;
        sumG += pixels[i * 4 + 1] / 255.0;
        sumB += pixels[i * 4 + 2] / 255.0;
        ++count;
    }
    if (count > 0) {
        averageColor[0] = static_cast<float>(sumR / count);
        averageColor[1] = static_cast<float>(sumG / count);
        averageColor[2] = static_cast<float>(sumB / count);
    } else {
        averageColor[0] = averageColor[1] = averageColor[2] = 0.5f;
    }
    return texture;
}

} // namespace

std::string toLowerAscii(std::string_view value) {
    std::string result(value);
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return result;
}

TextureLibrary::~TextureLibrary() {
    // OpenGL resources must be deleted by shutdown() while the context is alive.
    textures_.clear();
}

bool TextureLibrary::initialize(const std::filesystem::path& executableDirectory) {
    shutdown();
    textureFolder_ = executableDirectory / "textures";
    std::error_code ec;
    std::filesystem::create_directories(textureFolder_, ec);
    if (!initializeBuiltins()) {
        return false;
    }
    initialized_ = true;
    std::vector<std::string> warnings;
    rescan(warnings);
    return true;
}

bool TextureLibrary::initializeBuiltins() {
    if (!createBuiltin("__TB_empty", "Bare / untextured", false, 256, bare_)) {
        return false;
    }
    if (!createBuiltin("__MISSING__", "Missing texture", true, 256, missing_)) {
        return false;
    }
    return true;
}

bool TextureLibrary::createBuiltin(const char* key, const char* displayName, bool missing,
                                   int size, TextureAsset& out) {
    std::vector<unsigned char> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4);
    const int cellSize = size / 8;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const int cell = ((x / cellSize) + (y / cellSize)) & 1;
            unsigned char r = 0;
            unsigned char g = 0;
            unsigned char b = 0;
            if (missing) {
                r = cell ? 255 : 22;
                g = cell ? 32 : 12;
                b = cell ? 224 : 26;
            } else {
                r = cell ? 64 : 48;
                g = cell ? 70 : 53;
                b = cell ? 80 : 61;
            }

            // Subtle vignette and grain keep the placeholder readable without
            // looking like a missing texture.
            const float fx = (x + 0.5f) / size;
            const float fy = (y + 0.5f) / size;
            const float edge = std::min(std::min(fx, 1.0f - fx), std::min(fy, 1.0f - fy));
            if (!missing && edge < 0.012f) {
                r = 214;
                g = 132;
                b = 48;
            }
            const int noise = static_cast<int>((x * 13 + y * 29) % 9) - 4;
            const int alpha = 255;
            const size_t index = (static_cast<size_t>(y) * size + x) * 4;
            pixels[index + 0] = static_cast<unsigned char>(
                std::clamp(static_cast<int>(r) + noise, 0, 255));
            pixels[index + 1] = static_cast<unsigned char>(
                std::clamp(static_cast<int>(g) + noise, 0, 255));
            pixels[index + 2] = static_cast<unsigned char>(
                std::clamp(static_cast<int>(b) + noise, 0, 255));
            pixels[index + 3] = static_cast<unsigned char>(alpha);
        }
    }

    out = TextureAsset{};
    out.name = displayName;
    out.key = toLowerAscii(key);
    out.width = size;
    out.height = size;
    out.builtin = true;
    out.bare = !missing;
    out.missing = missing;
    out.glTexture = uploadTextureRgba(pixels.data(), size, size, out.averageColor);
    return out.glTexture != 0;
}

unsigned int TextureLibrary::uploadRgba(const unsigned char* pixels, int width, int height,
                                        float averageColor[3]) {
    return uploadTextureRgba(pixels, width, height, averageColor);
}

void TextureLibrary::shutdown() {
    for (TextureAsset& texture : textures_) {
        if (texture.glTexture != 0) {
            glDeleteTextures(1, &texture.glTexture);
            texture.glTexture = 0;
        }
    }
    textures_.clear();
    if (bare_.glTexture != 0) {
        glDeleteTextures(1, &bare_.glTexture);
        bare_.glTexture = 0;
    }
    if (missing_.glTexture != 0) {
        glDeleteTextures(1, &missing_.glTexture);
        missing_.glTexture = 0;
    }
    bare_ = TextureAsset{};
    missing_ = TextureAsset{};
    initialized_ = false;
}

bool TextureLibrary::isSupportedImage(const std::filesystem::path& path) {
    std::string extension = toLowerAscii(pathToUtf8(path.extension()));
    static const char* kExtensions[] = {".png", ".jpg", ".jpeg", ".tga", ".bmp",
                                        ".gif", ".psd", ".hdr", ".pic", ".pnm",
                                        ".pgm", ".ppm", ".pbm"};
    for (const char* supported : kExtensions) {
        if (extension == supported) {
            return true;
        }
    }
    return false;
}

std::string TextureLibrary::supportedExtensionList() {
    return "PNG  JPG  TGA  BMP  GIF  PSD  HDR  PNM";
}

bool TextureLibrary::loadTexture(const std::filesystem::path& path, TextureAsset& asset,
                                 std::string& error) {
    stbi_set_flip_vertically_on_load(1);
    FILE* file = _wfopen(path.c_str(), L"rb");
    if (file == nullptr) {
        error = "Cannot open " + pathToUtf8(path.filename());
        return false;
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load_from_file(file, &width, &height, &channels, 4);
    std::fclose(file);
    if (pixels == nullptr) {
        const char* reason = stbi_failure_reason();
        error = "Cannot decode " + pathToUtf8(path.filename()) + ": " +
                (reason != nullptr ? reason : "unknown image error");
        return false;
    }
    if (width <= 0 || height <= 0 || width > kMaxTextureSize || height > kMaxTextureSize) {
        stbi_image_free(pixels);
        error = "Unsupported image size in " + pathToUtf8(path.filename());
        return false;
    }

    float averageColor[3] = {0.5f, 0.5f, 0.5f};
    const unsigned int texture = uploadTextureRgba(pixels, width, height, averageColor);
    stbi_image_free(pixels);
    if (texture == 0) {
        error = "OpenGL could not upload " + pathToUtf8(path.filename());
        return false;
    }

    asset.glTexture = texture;
    asset.sourcePath = path;
    asset.width = width;
    asset.height = height;
    asset.averageColor[0] = averageColor[0];
    asset.averageColor[1] = averageColor[1];
    asset.averageColor[2] = averageColor[2];
    return true;
}

const TextureAsset* TextureLibrary::findByName(std::string_view name) const {
    const std::string key = toLowerAscii(name);
    for (const TextureAsset& texture : textures_) {
        if (texture.key == key) {
            return &texture;
        }
    }
    return nullptr;
}

const TextureAsset* TextureLibrary::findForFace(std::string_view mapTexture) const {
    const std::string stem = mapTextureStem(mapTexture);
    if (isAlreadyBare(stem)) {
        return &bare_;
    }
    const std::string key = toLowerAscii(stem);
    for (const TextureAsset& texture : textures_) {
        if (texture.key == key) {
            return &texture;
        }
    }
    return nullptr;
}

const TextureAsset& TextureLibrary::resolve(std::string_view mapTexture) const {
    if (const TextureAsset* found = findForFace(mapTexture)) {
        return *found;
    }
    return missing_;
}

bool TextureLibrary::keyExists(std::string_view key) const {
    const std::string lower = toLowerAscii(key);
    if (lower == bare_.key || lower == missing_.key) {
        return true;
    }
    for (const TextureAsset& texture : textures_) {
        if (texture.key == lower) {
            return true;
        }
    }
    return false;
}

int TextureLibrary::rescan(std::vector<std::string>& warnings) {
    // Delete all imported textures; built-ins stay alive.
    for (TextureAsset& texture : textures_) {
        if (texture.glTexture != 0) {
            glDeleteTextures(1, &texture.glTexture);
        }
    }
    textures_.clear();
    warnings.clear();
    startupWarnings_.clear();

    if (!initialized_) {
        return 0;
    }

    std::error_code ec;
    std::filesystem::create_directories(textureFolder_, ec);
    if (!std::filesystem::exists(textureFolder_, ec)) {
        warnings.push_back("Texture folder could not be created: " +
                           pathToUtf8(textureFolder_));
        startupWarnings_ = warnings;
        return 0;
    }

    std::vector<std::filesystem::path> files;
    std::filesystem::recursive_directory_iterator iterator(
        textureFolder_, std::filesystem::directory_options::skip_permission_denied, ec);
    const std::filesystem::recursive_directory_iterator end;
    if (!ec) {
        for (; iterator != end; iterator.increment(ec)) {
            if (ec) {
                ec.clear();
                continue;
            }
            if (!iterator->is_regular_file(ec)) {
                ec.clear();
                continue;
            }
            if (isSupportedImage(iterator->path())) {
                files.push_back(iterator->path());
            }
        }
    }
    std::sort(files.begin(), files.end(),
              [](const std::filesystem::path& a, const std::filesystem::path& b) {
                  return toLowerAscii(pathToUtf8(a.filename())) <
                         toLowerAscii(pathToUtf8(b.filename()));
              });

    int loaded = 0;
    for (const std::filesystem::path& path : files) {
        std::string name = sanitizeTextureStem(pathToUtf8(path.stem()));
        const std::string key = toLowerAscii(name);
        if (keyExists(key)) {
            warnings.push_back("Duplicate texture name ignored: " + name);
            continue;
        }
        TextureAsset asset;
        std::string error;
        if (!loadTexture(path, asset, error)) {
            warnings.push_back(error);
            continue;
        }
        asset.name = name;
        asset.key = key;
        asset.builtin = false;
        textures_.push_back(std::move(asset));
        ++loaded;
    }
    std::sort(textures_.begin(), textures_.end(),
              [](const TextureAsset& a, const TextureAsset& b) {
                  return toLowerAscii(a.name) < toLowerAscii(b.name);
              });
    startupWarnings_ = warnings;
    return loaded;
}

int TextureLibrary::importFiles(const std::vector<std::filesystem::path>& files,
                                std::vector<std::string>& messages) {
    messages.clear();
    std::error_code ec;
    std::filesystem::create_directories(textureFolder_, ec);
    if (ec) {
        messages.push_back("Could not create the textures folder");
        return 0;
    }

    int imported = 0;
    for (const std::filesystem::path& source : files) {
        if (!std::filesystem::is_regular_file(source, ec)) {
            messages.push_back("Not a file: " + pathToUtf8(source.filename()));
            continue;
        }
        if (!isSupportedImage(source)) {
            messages.push_back("Unsupported image format: " + pathToUtf8(source.filename()));
            continue;
        }

        const bool alreadyInTextureFolder = pathParentEquals(source, textureFolder_);
        std::string baseName = sanitizeTextureStem(pathToUtf8(source.stem()));
        std::string extension = toLowerAscii(pathToUtf8(source.extension()));
        std::filesystem::path destination = source;

        if (alreadyInTextureFolder) {
            const std::string existingKey = toLowerAscii(baseName);
            if (keyExists(existingKey)) {
                messages.push_back(baseName + " is already in the texture library");
                continue;
            }
        } else {
            std::string candidate = baseName;
            int suffix = 2;
            while (keyExists(toLowerAscii(candidate)) ||
                   std::filesystem::exists(textureFolder_ / (candidate + extension), ec)) {
                candidate = baseName + "_" + std::to_string(suffix++);
            }
            baseName = candidate;
            destination = textureFolder_ / (baseName + extension);
            std::filesystem::copy_file(source, destination,
                                       std::filesystem::copy_options::skip_existing, ec);
            if (ec) {
                messages.push_back("Could not copy " + pathToUtf8(source.filename()));
                ec.clear();
                continue;
            }
        }

        TextureAsset asset;
        std::string error;
        if (!loadTexture(destination, asset, error)) {
            messages.push_back(error);
            if (!alreadyInTextureFolder) {
                std::filesystem::remove(destination, ec);
                ec.clear();
            }
            continue;
        }
        asset.name = baseName;
        asset.key = toLowerAscii(baseName);
        asset.builtin = false;
        textures_.push_back(std::move(asset));
        ++imported;
    }

    std::sort(textures_.begin(), textures_.end(),
              [](const TextureAsset& a, const TextureAsset& b) {
                  return toLowerAscii(a.name) < toLowerAscii(b.name);
              });
    return imported;
}

} // namespace px
