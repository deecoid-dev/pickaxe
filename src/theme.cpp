#include "theme.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace px::theme {

float uiScale = 1.0f;
ImFont* regularFont = nullptr;
ImFont* boldFont = nullptr;

namespace {

ImVector<ImWchar> g_glyphRanges;

std::string windowsFontPath(const wchar_t* filename) {
    wchar_t directory[MAX_PATH]{};
    const UINT length = GetWindowsDirectoryW(directory, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return {};
    }
    std::wstring path = std::wstring(directory) + L"\\Fonts\\" + filename;
    const int needed = WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, nullptr, 0, nullptr,
                                           nullptr);
    if (needed <= 1) {
        return {};
    }
    std::string result(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, result.data(), needed, nullptr, nullptr);
    return result;
}

} // namespace

void loadFonts(float dpiScale) {
    uiScale = std::clamp(dpiScale, 0.75f, 2.5f);
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
    builder.AddText("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789");
    builder.AddText("[]{}()<>+-*/\\|=!@#$%^&*;:,.'\"`~_ \t");
    // UTF-8 byte escapes keep this source ASCII while adding a few useful
    // symbols (arrows, bullets, degree, ellipsis, check marks).
    builder.AddText("\xE2\x86\x90\xE2\x86\x92\xE2\x86\x91\xE2\x86\x93"
                    "\xE2\x80\xA2\xC3\x97\xC2\xB0\xE2\x80\xA6\xE2\x80\x94"
                    "\xE2\x80\x93\xE2\x9C\x93\xE2\x9C\x94\xE2\x96\xA0"
                    "\xE2\x96\xA1\xE2\x97\x8F\xE2\x97\x8B");
    builder.BuildRanges(&g_glyphRanges);

    const float regularSize = std::round(16.0f * uiScale);
    const float boldSize = std::round(17.0f * uiScale);
    const std::string regularPath = windowsFontPath(L"segoeui.ttf");
    const std::string boldPath = windowsFontPath(L"segoeuib.ttf");

    regularFont = nullptr;
    if (!regularPath.empty()) {
        regularFont = io.Fonts->AddFontFromFileTTF(regularPath.c_str(), regularSize, nullptr,
                                                  g_glyphRanges.Data);
    }
    if (regularFont == nullptr) {
        regularFont = io.Fonts->AddFontDefault();
    }
    if (!boldPath.empty()) {
        boldFont = io.Fonts->AddFontFromFileTTF(boldPath.c_str(), boldSize, nullptr,
                                                g_glyphRanges.Data);
    }
    if (boldFont == nullptr) {
        boldFont = regularFont;
    }
    io.FontDefault = regularFont;
}

void applyStyle(float dpiScale) {
    ImGuiStyle& style = ImGui::GetStyle();
    ImGui::StyleColorsDark();

    style.WindowPadding = ImVec2(10.0f, 9.0f);
    style.FramePadding = ImVec2(9.0f, 5.0f);
    style.CellPadding = ImVec2(7.0f, 4.0f);
    style.ItemSpacing = ImVec2(8.0f, 7.0f);
    style.ItemInnerSpacing = ImVec2(6.0f, 5.0f);
    style.IndentSpacing = 18.0f;
    style.ScrollbarSize = 12.0f;
    style.GrabMinSize = 10.0f;

    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;

    style.WindowRounding = 4.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 3.0f;
    style.PopupRounding = 5.0f;
    style.ScrollbarRounding = 7.0f;
    style.GrabRounding = 3.0f;
    style.TabRounding = 3.0f;

    style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    style.ButtonTextAlign = ImVec2(0.5f, 0.5f);
    style.SelectableTextAlign = ImVec2(0.0f, 0.5f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = ImVec4(0.847f, 0.871f, 0.910f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.475f, 0.514f, 0.573f, 1.00f);
    c[ImGuiCol_WindowBg] = ImVec4(0.078f, 0.094f, 0.110f, 1.00f);
    c[ImGuiCol_ChildBg] = ImVec4(0.094f, 0.110f, 0.129f, 1.00f);
    c[ImGuiCol_PopupBg] = ImVec4(0.118f, 0.137f, 0.161f, 0.985f);
    c[ImGuiCol_Border] = ImVec4(0.180f, 0.212f, 0.251f, 1.00f);
    c[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_FrameBg] = ImVec4(0.125f, 0.149f, 0.176f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.165f, 0.196f, 0.231f, 1.00f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.200f, 0.239f, 0.278f, 1.00f);
    c[ImGuiCol_TitleBg] = ImVec4(0.086f, 0.102f, 0.122f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.110f, 0.129f, 0.153f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed] = ImVec4(0.080f, 0.094f, 0.110f, 1.00f);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.086f, 0.102f, 0.122f, 1.00f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.070f, 0.082f, 0.098f, 1.00f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.220f, 0.251f, 0.290f, 1.00f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.290f, 0.333f, 0.380f, 1.00f);
    c[ImGuiCol_ScrollbarGrabActive] = accent();
    c[ImGuiCol_CheckMark] = accent();
    c[ImGuiCol_SliderGrab] = accent();
    c[ImGuiCol_SliderGrabActive] = ImVec4(1.00f, 0.69f, 0.38f, 1.00f);
    c[ImGuiCol_Button] = ImVec4(0.145f, 0.169f, 0.200f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.196f, 0.231f, 0.270f, 1.00f);
    c[ImGuiCol_ButtonActive] = accentDim();
    c[ImGuiCol_Header] = ImVec4(0.161f, 0.188f, 0.220f, 1.00f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.208f, 0.243f, 0.282f, 1.00f);
    c[ImGuiCol_HeaderActive] = accentDim();
    c[ImGuiCol_Separator] = ImVec4(0.169f, 0.196f, 0.231f, 1.00f);
    c[ImGuiCol_SeparatorHovered] = ImVec4(0.70f, 0.44f, 0.20f, 1.00f);
    c[ImGuiCol_SeparatorActive] = accent();
    c[ImGuiCol_ResizeGrip] = ImVec4(0.30f, 0.34f, 0.39f, 0.35f);
    c[ImGuiCol_ResizeGripHovered] = ImVec4(0.80f, 0.49f, 0.20f, 0.60f);
    c[ImGuiCol_ResizeGripActive] = accent();
    c[ImGuiCol_Tab] = ImVec4(0.125f, 0.149f, 0.176f, 1.00f);
    c[ImGuiCol_TabHovered] = ImVec4(0.20f, 0.24f, 0.28f, 1.00f);
    c[ImGuiCol_TabSelected] = ImVec4(0.173f, 0.200f, 0.235f, 1.00f);
    c[ImGuiCol_TabSelectedOverline] = accent();
    c[ImGuiCol_TabDimmed] = ImVec4(0.10f, 0.12f, 0.14f, 1.00f);
    c[ImGuiCol_TabDimmedSelected] = ImVec4(0.14f, 0.16f, 0.19f, 1.00f);
    c[ImGuiCol_PlotLines] = ImVec4(0.65f, 0.68f, 0.72f, 1.00f);
    c[ImGuiCol_PlotLinesHovered] = accent();
    c[ImGuiCol_PlotHistogram] = accent();
    c[ImGuiCol_PlotHistogramHovered] = ImVec4(1.00f, 0.69f, 0.38f, 1.00f);
    c[ImGuiCol_TableHeaderBg] = ImVec4(0.125f, 0.149f, 0.176f, 1.00f);
    c[ImGuiCol_TableBorderStrong] = ImVec4(0.18f, 0.21f, 0.25f, 1.00f);
    c[ImGuiCol_TableBorderLight] = ImVec4(0.13f, 0.15f, 0.18f, 1.00f);
    c[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 1.00f, 1.00f, 0.025f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(1.00f, 0.604f, 0.230f, 0.30f);
    c[ImGuiCol_DragDropTarget] = accent();
    c[ImGuiCol_NavHighlight] = accent();
    c[ImGuiCol_NavWindowingHighlight] = accent();
    c[ImGuiCol_NavWindowingDimBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.55f);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.62f);

    uiScale = std::clamp(dpiScale, 0.75f, 2.5f);
    style.ScaleAllSizes(uiScale);
}

} // namespace px::theme
