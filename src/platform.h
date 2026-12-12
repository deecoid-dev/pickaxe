#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace px {

std::string pathToUtf8(const std::filesystem::path& path);
std::filesystem::path utf8ToPath(std::string_view text);

std::vector<std::filesystem::path> showOpenImageDialog(void* windowHandle);
std::optional<std::filesystem::path> showOpenMapDialog(void* windowHandle);
std::optional<std::filesystem::path> showSaveMapDialog(void* windowHandle,
                                                       const std::filesystem::path& currentPath);
void showInExplorer(const std::filesystem::path& path);

} // namespace px
