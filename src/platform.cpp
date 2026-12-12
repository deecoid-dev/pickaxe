#include "platform.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <system_error>

namespace px {

std::string pathToUtf8(const std::filesystem::path& path) {
    const std::wstring wide = path.wstring();
    if (wide.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(),
                                           static_cast<int>(wide.size()), nullptr, 0, nullptr,
                                           nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string result(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), result.data(),
                        needed, nullptr, nullptr);
    return result;
}

std::filesystem::path utf8ToPath(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                           nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring result(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(),
                        needed);
    return std::filesystem::path(result);
}

namespace {

std::wstring currentFileName(const std::filesystem::path& path) {
    return path.empty() ? std::wstring(L"untitled.map") : path.filename().wstring();
}

std::wstring currentFileDirectory(const std::filesystem::path& path) {
    if (path.empty()) {
        return {};
    }
    return path.parent_path().wstring();
}

} // namespace

std::vector<std::filesystem::path> showOpenImageDialog(void* windowHandle) {
    std::vector<wchar_t> buffer(65536, L'\0');
    const wchar_t* filter =
        L"Images - PNG first (*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.gif;*.psd;*.hdr)\0"
        L"*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.gif;*.psd;*.hdr;*.pic;*.pnm;*.pgm;*.ppm;*.pbm\0"
        L"PNG images (*.png)\0*.png\0"
        L"All images\0*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.gif;*.psd;*.hdr;*.pic;*.pnm;*.pgm;*.ppm;*.pbm\0"
        L"All files (*.*)\0*.*\0\0";

    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = static_cast<HWND>(windowHandle);
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrTitle = L"Import textures";
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT |
                   OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) {
        return {};
    }

    std::vector<std::wstring> parts;
    const wchar_t* cursor = buffer.data();
    while (*cursor != L'\0') {
        parts.emplace_back(cursor);
        cursor += parts.back().size() + 1;
    }
    if (parts.empty()) {
        return {};
    }

    std::vector<std::filesystem::path> results;
    std::error_code ec;
    if (parts.size() == 1) {
        results.emplace_back(parts.front());
    } else {
        const std::filesystem::path directory(parts.front());
        if (std::filesystem::is_directory(directory, ec)) {
            for (size_t i = 1; i < parts.size(); ++i) {
                results.push_back(directory / parts[i]);
            }
        } else {
            results.emplace_back(parts.front());
        }
    }
    return results;
}

std::optional<std::filesystem::path> showOpenMapDialog(void* windowHandle) {
    std::vector<wchar_t> buffer(32768, L'\0');
    const wchar_t* filter =
        L"Quake / GoldSource maps (*.map)\0*.map\0"
        L"All files (*.*)\0*.*\0\0";

    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = static_cast<HWND>(windowHandle);
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrTitle = L"Open map";
    dialog.lpstrDefExt = L"map";
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY |
                   OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) {
        return std::nullopt;
    }
    return std::filesystem::path(buffer.data());
}

std::optional<std::filesystem::path> showSaveMapDialog(void* windowHandle,
                                                       const std::filesystem::path& currentPath) {
    std::vector<wchar_t> buffer(32768, L'\0');
    const std::wstring filename = currentFileName(currentPath);
    std::copy(filename.begin(), filename.end(), buffer.begin());
    buffer[std::min(filename.size(), buffer.size() - 1)] = L'\0';

    const std::wstring initialDirectory = currentFileDirectory(currentPath);
    const wchar_t* filter =
        L"Quake / GoldSource maps (*.map)\0*.map\0"
        L"All files (*.*)\0*.*\0\0";

    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = static_cast<HWND>(windowHandle);
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrTitle = L"Save map as";
    dialog.lpstrDefExt = L"map";
    dialog.lpstrInitialDir = initialDirectory.empty() ? nullptr : initialDirectory.c_str();
    dialog.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY |
                   OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog)) {
        return std::nullopt;
    }

    std::filesystem::path result(buffer.data());
    if (result.extension().empty()) {
        result.replace_extension(L"map");
    }
    return result;
}

void showInExplorer(const std::filesystem::path& path) {
    std::error_code ec;
    if (path.empty() || !std::filesystem::exists(path, ec)) {
        return;
    }
    if (std::filesystem::is_directory(path, ec)) {
        ShellExecuteW(nullptr, L"open", path.wstring().c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
    } else {
        const std::wstring parameters = L"/select,\"" + path.wstring() + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", parameters.c_str(), nullptr,
                      SW_SHOWNORMAL);
    }
}

} // namespace px
