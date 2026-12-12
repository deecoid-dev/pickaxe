#pragma once

#include "imgui.h"

namespace px::theme {

extern float uiScale;
extern ImFont* regularFont;
extern ImFont* boldFont;

void loadFonts(float dpiScale);
void applyStyle(float dpiScale);

// Shared palette helpers (ImU32, suitable for ImDrawList).
constexpr ImU32 accentU32 = IM_COL32(255, 154, 59, 255);
constexpr ImU32 accentSoftU32 = IM_COL32(255, 154, 59, 48);
constexpr ImU32 textU32 = IM_COL32(216, 222, 232, 255);
constexpr ImU32 textMutedU32 = IM_COL32(138, 148, 162, 255);
constexpr ImU32 panelU32 = IM_COL32(24, 28, 34, 255);
constexpr ImU32 panelAltU32 = IM_COL32(30, 35, 42, 255);
constexpr ImU32 borderU32 = IM_COL32(47, 55, 66, 255);
constexpr ImU32 viewportTopU32 = IM_COL32(32, 39, 49, 255);
constexpr ImU32 viewportBottomU32 = IM_COL32(14, 17, 22, 255);

inline ImVec4 accent() { return ImVec4(1.00f, 0.604f, 0.230f, 1.0f); }
inline ImVec4 accentDim() { return ImVec4(0.82f, 0.46f, 0.16f, 1.0f); }
inline ImVec4 muted() { return ImVec4(0.50f, 0.55f, 0.62f, 1.0f); }

} // namespace px::theme
