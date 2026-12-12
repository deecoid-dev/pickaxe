#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace px {

struct TextureAsset {
    std::string name;   // Map-friendly name, for example "brick01".
    std::string key;    // Lower-case lookup key.
    std::filesystem::path sourcePath;
    unsigned int glTexture = 0;
    int width = 0;
    int height = 0;
    bool builtin = false;
    bool bare = false;
    bool missing = false;
    float averageColor[3] = {0.5f, 0.5f, 0.5f};
};

class TextureLibrary {
public:
    ~TextureLibrary();

    bool initialize(const std::filesystem::path& executableDirectory);
    void shutdown();

    // Imported / discovered textures, sorted by name.
    const std::vector<TextureAsset>& textures() const { return textures_; }
    std::vector<TextureAsset>& texturesMutable() { return textures_; }

    const TextureAsset* findByName(std::string_view name) const;
    const TextureAsset* findForFace(std::string_view mapTexture) const;
    const TextureAsset& resolve(std::string_view mapTexture) const;

    const TextureAsset& bareTexture() const { return bare_; }
    const TextureAsset& missingTexture() const { return missing_; }

    int importFiles(const std::vector<std::filesystem::path>& files,
                    std::vector<std::string>& messages);
    int rescan(std::vector<std::string>& warnings);

    const std::filesystem::path& textureFolder() const { return textureFolder_; }
    const std::vector<std::string>& startupWarnings() const { return startupWarnings_; }

    static bool isSupportedImage(const std::filesystem::path& path);
    static std::string supportedExtensionList();

private:
    bool initializeBuiltins();
    bool loadTexture(const std::filesystem::path& path, TextureAsset& asset, std::string& error);
    bool createBuiltin(const char* key, const char* displayName, bool missing, int size,
                       TextureAsset& out);
    unsigned int uploadRgba(const unsigned char* pixels, int width, int height,
                            float averageColor[3]);
    std::string uniqueName(std::string base, const std::filesystem::path& extension) const;
    bool keyExists(std::string_view key) const;

    std::filesystem::path textureFolder_;
    std::vector<TextureAsset> textures_;
    TextureAsset bare_;
    TextureAsset missing_;
    std::vector<std::string> startupWarnings_;
    bool initialized_ = false;
};

std::string toLowerAscii(std::string_view value);

} // namespace px
