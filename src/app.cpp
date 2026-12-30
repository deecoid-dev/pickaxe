#include "app.h"

#include "entity_templates.h"
#include "platform.h"
#include "theme.h"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <limits>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace px {
namespace {

constexpr ImGuiWindowFlags kFixedWindowFlags =
    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
    ImGuiWindowFlags_NoBringToFrontOnFocus;

constexpr ImGuiWindowFlags kPanelFlags =
    kFixedWindowFlags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

constexpr ImGuiWindowFlags kViewportFlags =
    kFixedWindowFlags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
    ImGuiWindowFlags_NoBackground;

constexpr ImU32 kWarningU32 = IM_COL32(255, 185, 92, 255);
constexpr ImU32 kErrorU32 = IM_COL32(255, 107, 92, 255);
constexpr ImU32 kSuccessU32 = IM_COL32(125, 209, 139, 255);

float S(float value) {
    return value * theme::uiScale;
}

std::string trimCopy(std::string_view text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

bool isValidClassName(std::string_view name) {
    if (name.empty()) {
        return false;
    }
    for (char c : name) {
        const unsigned char ch = static_cast<unsigned char>(c);
        if (std::isspace(ch) || ch < 32 || c == '"' || c == '{' || c == '}') {
            return false;
        }
    }
    return true;
}

std::string formatOriginLabel(const Vec3& origin) {
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "%.6g %.6g %.6g", static_cast<double>(origin.x),
                  static_cast<double>(origin.y), static_cast<double>(origin.z));
    return buffer;
}

std::string lowerCopy(std::string_view text) {
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return result;
}

bool containsNoCase(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    return lowerCopy(haystack).find(lowerCopy(needle)) != std::string::npos;
}

std::string displayTextureName(const std::string& texture) {
    if (texture.empty() || texture == kUnassignedTexture) {
        return "Bare";
    }
    return texture;
}

std::string joinMessages(const std::vector<std::string>& messages, size_t limit = 8) {
    std::string joined;
    const size_t count = std::min(messages.size(), limit);
    for (size_t i = 0; i < count; ++i) {
        if (!joined.empty()) {
            joined += "\n";
        }
        joined += messages[i];
    }
    if (messages.size() > limit) {
        joined += "\n... and " + std::to_string(messages.size() - limit) + " more";
    }
    return joined;
}

void drawSectionHeader(const char* label) {
    ImGui::Dummy(ImVec2(0.0f, S(3.0f)));
    ImGui::PushFont(theme::boldFont);
    ImGui::PushStyleColor(ImGuiCol_Text, theme::accent());
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(58, 66, 78, 255));
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.0f, S(1.0f)));
}

void wrappedMuted(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

bool accentButton(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f)) {
    ImGui::PushStyleColor(ImGuiCol_Button, theme::accent());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 0.70f, 0.38f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::accentDim());
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.08f, 0.075f, 0.06f, 1.0f));
    const bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return clicked;
}

void tooltipText(const char* text) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        ImGui::SetTooltip("%s", text);
    }
}

ImTextureID textureId(unsigned int glTexture) {
    return static_cast<ImTextureID>(glTexture);
}

void drawCheckerboard(ImDrawList* drawList, const ImVec2& minimum, const ImVec2& maximum,
                      float cell, float rounding) {
    drawList->AddRectFilled(minimum, maximum, IM_COL32(22, 25, 30, 255), rounding);
    drawList->PushClipRect(minimum, maximum, true);
    bool alternate = false;
    for (float y = minimum.y; y < maximum.y; y += cell) {
        bool rowAlternate = alternate;
        for (float x = minimum.x; x < maximum.x; x += cell) {
            const ImU32 color =
                rowAlternate ? IM_COL32(48, 53, 62, 255) : IM_COL32(35, 39, 46, 255);
            drawList->AddRectFilled(ImVec2(x, y),
                                    ImVec2(std::min(x + cell, maximum.x),
                                           std::min(y + cell, maximum.y)),
                                    color);
            rowAlternate = !rowAlternate;
        }
        alternate = !alternate;
    }
    drawList->PopClipRect();
}

void drawTexturePreview(ImDrawList* drawList, const TextureAsset& texture, const ImVec2& minimum,
                        const ImVec2& maximum, float rounding) {
    drawCheckerboard(drawList, minimum, maximum, S(8.0f), rounding);
    if (texture.glTexture != 0) {
        drawList->AddImageRounded(textureId(texture.glTexture), minimum, maximum, ImVec2(0.0f, 1.0f),
                                  ImVec2(1.0f, 0.0f), IM_COL32_WHITE, rounding);
    }
}

void drawPaneHeader(ImDrawList* drawList, const ImVec2& minimum, const ImVec2& maximum,
                    const char* title, const char* subtitle, bool accentLine) {
    drawList->AddRectFilled(minimum, maximum, IM_COL32(24, 29, 36, 255));
    drawList->AddLine(ImVec2(minimum.x, maximum.y - 1.0f),
                      ImVec2(maximum.x, maximum.y - 1.0f), IM_COL32(46, 54, 65, 255), 1.0f);
    if (accentLine) {
        drawList->AddRectFilled(minimum, ImVec2(minimum.x + S(3.0f), maximum.y),
                                theme::accentU32);
    }
    ImFont* previous = ImGui::GetFont();
    ImGui::PushFont(theme::boldFont);
    drawList->AddText(ImVec2(minimum.x + S(12.0f),
                             minimum.y + (maximum.y - minimum.y - ImGui::GetFontSize()) * 0.5f),
                      theme::textU32, title);
    ImGui::PopFont();
    (void)previous;

    ImFont* subtitleFont = theme::regularFont != nullptr ? theme::regularFont : ImGui::GetFont();
    const ImVec2 subtitleSize = subtitleFont->CalcTextSizeA(ImGui::GetFontSize() * 0.82f,
                                                             FLT_MAX, 0.0f, subtitle);
    drawList->AddText(subtitleFont, ImGui::GetFontSize() * 0.82f,
                      ImVec2(maximum.x - subtitleSize.x - S(12.0f),
                             minimum.y + (maximum.y - minimum.y - subtitleSize.y) * 0.5f),
                      theme::textMutedU32, subtitle);
}

void toolbarSeparator() {
    ImGui::SameLine(0.0f, S(6.0f));
    const ImVec2 position = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(S(1.0f), S(24.0f)));
    ImGui::GetWindowDrawList()->AddLine(ImVec2(position.x, position.y + S(2.0f)),
                                        ImVec2(position.x, position.y + S(24.0f)),
                                        theme::borderU32, 1.0f);
    ImGui::SameLine(0.0f, S(9.0f));
}

ImVec2 clampTooltipPosition(const ImVec2& position, const ImVec2& size, const ImVec2& boundsMax) {
    return ImVec2(std::min(position.x, boundsMax.x - size.x - S(6.0f)),
                  std::min(position.y, boundsMax.y - size.y - S(6.0f)));
}

} // namespace

App::App() = default;
App::~App() = default;

bool App::initialize(void* windowHandle, const std::filesystem::path& executableDirectory,
                     const std::string& initialMapPath, std::string& error) {
    windowHandle_ = windowHandle;
    executableDirectory_ = executableDirectory;

    map_.newDocument();
    clearSelection();
    camera_.position = {-640.0f, -640.0f, 520.0f};
    camera_.yaw = -135.0f;
    camera_.pitch = -26.0f;
    view2DCenter_ = {0.0f, 0.0f};
    view2DZoom_ = 0.32f;
    activeTextureName_ = kUnassignedTexture;

    if (!textures_.initialize(executableDirectory_)) {
        error = "Could not initialize the texture library.";
        return false;
    }

    const auto& startupWarnings = textures_.startupWarnings();
    if (!startupWarnings.empty()) {
        setStatus(std::to_string(startupWarnings.size()) +
                      " texture file(s) could not be loaded. See the texture folder.",
                  ToastKind::Error);
    } else {
        setStatus("Ready. Import textures, then draw a box in the Top view.", ToastKind::Info);
    }

    if (!initialMapPath.empty()) {
        openMapPath(utf8ToPath(initialMapPath));
    } else {
        AABB defaultBounds;
        defaultBounds.expand(Vec3{-256.0f, -256.0f, 0.0f});
        defaultBounds.expand(Vec3{256.0f, 256.0f, 128.0f});
        camera_.resetAt(defaultBounds, 1.6f);
        fitTopView(defaultBounds);
    }

    resetHistory();
    error.clear();
    return true;
}

void App::shutdown() {
    textures_.shutdown();
}

std::wstring App::windowTitle() const {
    std::string title = "Pickaxe - " + map_.displayName();
    if (map_.modified) {
        title += " *";
    }
    return utf8ToPath(title).wstring();
}

std::filesystem::path App::screenshotsFolder() const {
    return executableDirectory_ / "screenshots";
}

std::filesystem::path App::makeScreenshotPath() const {
    const auto now = std::chrono::system_clock::now();
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) %
        1000;
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    std::tm localTime{};
    localtime_s(&localTime, &seconds);

    char stamp[32] = {};
    std::strftime(stamp, sizeof(stamp), "pickaxe_%Y%m%d_%H%M%S", &localTime);
    char suffix[8] = {};
    std::snprintf(suffix, sizeof(suffix), "%03d",
                  static_cast<int>(milliseconds.count()));

    std::string stem = std::string(stamp) + "_" + suffix;
    std::filesystem::path candidate = screenshotsFolder() / (stem + ".png");
    int attempt = 2;
    std::error_code error;
    while (std::filesystem::exists(candidate, error) && attempt < 1000) {
        candidate = screenshotsFolder() /
                    (stem + "_" + std::to_string(attempt) + ".png");
        ++attempt;
    }
    return candidate;
}

void App::requestScreenshot() {
    if (screenshotPending_ || screenshotReady_) {
        return;
    }
    screenshotPath_ = makeScreenshotPath();
    screenshotPending_ = true;
    screenshotReady_ = false;
    screenshotDelay_ = 0.15f;
    setStatus("Taking screenshot...");
}

void App::finishScreenshot(bool saved, const std::string& error) {
    screenshotPending_ = false;
    screenshotReady_ = false;
    screenshotDelay_ = 0.0f;
    if (saved) {
        std::error_code relativeError;
        std::filesystem::path shown =
            std::filesystem::relative(screenshotPath_, executableDirectory_, relativeError);
        setStatus("Screenshot saved: " + pathToUtf8(relativeError ? screenshotPath_ : shown),
                  ToastKind::Success);
    } else {
        setStatus("Screenshot failed: " + error, ToastKind::Error);
    }
}

void App::requestClose() {
    if (wantsQuit_) {
        return;
    }
    requestAction(PendingAction::Quit);
}

void App::queueDroppedFiles(const std::vector<std::filesystem::path>& files) {
    pendingDroppedFiles_.insert(pendingDroppedFiles_.end(), files.begin(), files.end());
}

void App::frame() {
    processDroppedFiles();
    updateSelectionValidity();

    ImGuiIO& io = ImGui::GetIO();
    if (screenshotPending_ && !screenshotReady_) {
        screenshotDelay_ -= io.DeltaTime;
        if (screenshotDelay_ <= 0.0f) {
            screenshotReady_ = true;
        }
    }
    const bool modalOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    handleGlobalShortcuts(modalOpen);

    float menuHeight = 0.0f;
    drawMainMenu(menuHeight);
    const float toolbarHeight = S(56.0f);
    const float statusHeight = S(28.0f);
    drawToolbar(menuHeight, toolbarHeight, io.DisplaySize.x);

    const float contentTop = menuHeight + toolbarHeight;
    const float contentHeight = std::max(1.0f, io.DisplaySize.y - contentTop - statusHeight);
    float leftWidth = std::min(S(252.0f), io.DisplaySize.x * 0.22f);
    float rightWidth = std::min(S(354.0f), io.DisplaySize.x * 0.28f);
    leftWidth = std::max(leftWidth, S(190.0f));
    rightWidth = std::max(rightWidth, S(270.0f));
    const float centerWidth =
        std::max(S(260.0f), io.DisplaySize.x - leftWidth - rightWidth);

    drawLeftPanel(0.0f, contentTop, leftWidth, contentHeight);
    drawRightPanel(io.DisplaySize.x - rightWidth, contentTop, rightWidth, contentHeight);
    drawViewport(leftWidth, contentTop, centerWidth, contentHeight);
    drawStatusBar(io.DisplaySize.y - statusHeight, statusHeight, io.DisplaySize.x);
    drawModals();

    if (firstFrame_) {
        // The view panes receive their real screen rectangles only once the
        // first layout pass has run, so re-frame the initial document here
        // instead of relying on the default rectangles from initialize().
        AABB bounds = mapBounds();
        if (!bounds.valid()) {
            bounds.expand(Vec3{-256.0f, -256.0f, 0.0f});
            bounds.expand(Vec3{256.0f, 256.0f, 128.0f});
        }
        const float aspect = rect3D_.height > 2.0f
                                 ? rect3D_.width / std::max(rect3D_.height, 1.0f)
                                 : 1.0f;
        camera_.resetAt(bounds, aspect);
        fitTopView(bounds);
        firstFrame_ = false;
    }
}

void App::renderScene() {
    ImGuiIO& io = ImGui::GetIO();
    if (rect3D_.width < 2.0f || rect3D_.height < 2.0f) {
        return;
    }
    SceneRenderState state;
    state.document = &map_;
    state.textures = &textures_;
    state.camera = camera_;
    state.rect = rect3D_;
    state.selectedBrushId = selectedBrushId_;
    state.selectedFace = selectedFace_;
    state.hoveredBrushId = hoveredBrushId_;
    state.hoveredFace = hoveredFace_;
    state.selectedEntityId = selectedEntityId_;
    state.hoveredEntityId = hoveredEntityId_;
    state.selectedPatchId = selectedPatchId_;
    state.hoveredPatchId = hoveredPatchId_;
    state.showGrid = showGrid_;
    renderer_.render(state, io.DisplaySize.x, io.DisplaySize.y);
}

void App::updateSelectionValidity() {
    if (selectedBrushId_ != 0 && map_.brushById(selectedBrushId_) == nullptr) {
        clearSelection();
    }
    if (selectedPatchId_ != 0 && map_.patchById(selectedPatchId_) == nullptr) {
        clearSelection();
    }
    if (selectedEntityId_ != 0) {
        const Entity* entity = map_.entityById(selectedEntityId_);
        if (entity == nullptr || entity == map_.worldEntity()) {
            selectedEntityId_ = 0;
            entityEditId_ = 0;
            entityEditHistoryPushed_ = false;
            entityOriginEditActive_ = false;
        }
    }
    if (hoveredBrushId_ != 0 && map_.brushById(hoveredBrushId_) == nullptr) {
        hoveredBrushId_ = 0;
        hoveredFace_ = -1;
    }
    if (hoveredBrush2D_ != 0 && map_.brushById(hoveredBrush2D_) == nullptr) {
        hoveredBrush2D_ = 0;
    }
    if (hoveredEntityId_ != 0 && map_.entityById(hoveredEntityId_) == nullptr) {
        hoveredEntityId_ = 0;
    }
    if (hoveredEntity2D_ != 0 && map_.entityById(hoveredEntity2D_) == nullptr) {
        hoveredEntity2D_ = 0;
    }
    if (hoveredPatchId_ != 0 && map_.patchById(hoveredPatchId_) == nullptr) {
        hoveredPatchId_ = 0;
    }
    if (hoveredPatch2D_ != 0 && map_.patchById(hoveredPatch2D_) == nullptr) {
        hoveredPatch2D_ = 0;
    }
    validateSelectedFace();
}

void App::handleGlobalShortcuts(bool modalOpen) {
    ImGuiIO& io = ImGui::GetIO();
    const bool typing = io.WantTextInput;
    if (ImGui::IsKeyPressed(ImGuiKey_F12, false)) {
        requestScreenshot();
    }
    if (modalOpen || typing) {
        return;
    }

    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N, false)) {
        requestAction(PendingAction::NewMap);
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O, false)) {
        requestAction(PendingAction::OpenMap);
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
        if (io.KeyShift) {
            saveDocumentAs();
        } else {
            saveDocument();
        }
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_I, false)) {
        importTexturesWithDialog();
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_E, false)) {
        openSpawnEntityDialog();
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_T, false)) {
        applyActiveTexture(selectedFace_ < 0);
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) {
        if (io.KeyShift) {
            redo();
        } else {
            undo();
        }
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) {
        redo();
    }
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
        deleteSelection();
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) {
        duplicateSelectedBrush();
    }
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) {
        frameSelection();
    }
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
        frameAll(false);
    }
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_B, false)) {
        tool_ = Tool::Box;
        setStatus("Box tool - drag in the Top view to create a brush.");
    }
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) {
        tool_ = Tool::Select;
        setStatus("Select tool.");
    }
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_M, false)) {
        tool_ = Tool::Move;
        setStatus("Move tool - drag in the Top view or use the gizmo axes in 3D.");
    }
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_R, false)) {
        tool_ = Tool::Rotate;
        setStatus("Rotate tool - drag a gizmo ring in the 3D view.");
    }
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        if (!cancelActiveTransforms()) {
            clearSelection();
        }
    }
}

void App::drawMainMenu(float& menuHeight) {
    if (!ImGui::BeginMainMenuBar()) {
        menuHeight = 0.0f;
        return;
    }
    menuHeight = ImGui::GetWindowSize().y;

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Map", "Ctrl+N")) {
            requestAction(PendingAction::NewMap);
        }
        if (ImGui::MenuItem("Open Map...", "Ctrl+O")) {
            requestAction(PendingAction::OpenMap);
        }
        if (ImGui::MenuItem("Save", "Ctrl+S")) {
            saveDocument();
        }
        if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S")) {
            saveDocumentAs();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Import Textures...", "Ctrl+I")) {
            importTexturesWithDialog();
        }
        if (ImGui::MenuItem("Open Textures Folder")) {
            showInExplorer(textures_.textureFolder());
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Exit")) {
            requestClose();
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, canUndo())) {
            undo();
        }
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, canRedo())) {
            redo();
        }
        ImGui::Separator();
        Brush* selected = map_.brushById(selectedBrushId_);
        const Entity* selectedEntity = map_.entityById(selectedEntityId_);
        if (ImGui::MenuItem("Apply Active Texture", "Ctrl+T", false, selected != nullptr)) {
            applyActiveTexture(selectedFace_ < 0);
        }
        if (ImGui::MenuItem("Make Selection Bare", nullptr, false, selected != nullptr)) {
            setSelectionBare(true);
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Duplicate Brush", "Ctrl+D", false, selected != nullptr)) {
            duplicateSelectedBrush();
        }
        if (ImGui::MenuItem(selectedEntity != nullptr ? "Delete Entity" : "Delete Brush", "Del",
                            false, selected != nullptr || selectedEntity != nullptr)) {
            deleteSelection();
        }
        if (ImGui::MenuItem("Deselect", "Esc", false,
                            selected != nullptr || selectedEntity != nullptr)) {
            clearSelection();
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("Frame Selection", "F")) {
            frameSelection();
        }
        if (ImGui::MenuItem("Frame All", "Home")) {
            frameAll(false);
        }
        if (ImGui::MenuItem("Reset Camera")) {
            frameAll(true);
        }
        ImGui::Separator();
        ImGui::MenuItem("Show Grid", nullptr, &showGrid_);
        ImGui::Separator();
        if (ImGui::MenuItem("Save Screenshot", "F12")) {
            requestScreenshot();
        }
        if (ImGui::MenuItem("Open Screenshots Folder")) {
            std::error_code error;
            std::filesystem::create_directories(screenshotsFolder(), error);
            showInExplorer(screenshotsFolder());
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Tools")) {
        if (ImGui::MenuItem("Spawn Entity...", "Ctrl+E")) {
            openSpawnEntityDialog();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Select", "V", tool_ == Tool::Select)) {
            tool_ = Tool::Select;
        }
        if (ImGui::MenuItem("Box", "B", tool_ == Tool::Box)) {
            tool_ = Tool::Box;
        }
        if (ImGui::MenuItem("Move", "M", tool_ == Tool::Move)) {
            tool_ = Tool::Move;
        }
        if (ImGui::MenuItem("Rotate", "R", tool_ == Tool::Rotate)) {
            tool_ = Tool::Rotate;
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Controls")) {
            showControlsPopupRequest_ = true;
        }
        if (ImGui::MenuItem("About Pickaxe")) {
            showAboutPopupRequest_ = true;
        }
        ImGui::EndMenu();
    }

    ImGui::EndMainMenuBar();
}

void App::drawToolbar(float top, float height, float windowWidth) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, top));
    ImGui::SetNextWindowSize(ImVec2(windowWidth, height));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.105f, 0.123f, 0.145f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(12.0f), S(7.0f)));
    ImGui::Begin("##toolbar", nullptr,
                 kFixedWindowFlags | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);

    const float buttonHeight = S(27.0f);
    if (ImGui::Button("New", ImVec2(0.0f, buttonHeight))) {
        requestAction(PendingAction::NewMap);
    }
    tooltipText("New map (Ctrl+N)");
    ImGui::SameLine();
    if (ImGui::Button("Open", ImVec2(0.0f, buttonHeight))) {
        requestAction(PendingAction::OpenMap);
    }
    tooltipText("Open .map (Ctrl+O)");
    ImGui::SameLine();
    if (ImGui::Button("Save", ImVec2(0.0f, buttonHeight))) {
        saveDocument();
    }
    tooltipText("Save map (Ctrl+S)");
    ImGui::SameLine();
    ImGui::BeginDisabled(!canUndo());
    if (ImGui::Button("Undo", ImVec2(S(52.0f), buttonHeight))) {
        undo();
    }
    ImGui::EndDisabled();
    tooltipText("Undo the last edit (Ctrl+Z)");
    ImGui::SameLine();
    ImGui::BeginDisabled(!canRedo());
    if (ImGui::Button("Redo", ImVec2(S(52.0f), buttonHeight))) {
        redo();
    }
    ImGui::EndDisabled();
    tooltipText("Redo the last undone edit (Ctrl+Y or Ctrl+Shift+Z)");
    ImGui::SameLine();
    if (ImGui::Button("Import textures", ImVec2(0.0f, buttonHeight))) {
        importTexturesWithDialog();
    }
    tooltipText("Import PNG / JPG / TGA / BMP / GIF / PSD / HDR");
    ImGui::SameLine();
    if (ImGui::Button("Spawn Entity", ImVec2(0.0f, buttonHeight))) {
        openSpawnEntityDialog();
    }
    tooltipText("Spawn a point entity by class name (Ctrl+E)");

    toolbarSeparator();

    auto toolButton = [&](const char* label, Tool tool, const char* tooltip) {
        const bool active = tool_ == tool;
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::accentDim());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.90f, 0.54f, 0.20f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.07f, 0.065f, 0.05f, 1.0f));
        }
        if (ImGui::Button(label, ImVec2(S(68.0f), buttonHeight))) {
            tool_ = tool;
            switch (tool) {
            case Tool::Box:
                setStatus("Box tool - drag in the Top view to create a brush.");
                break;
            case Tool::Select:
                setStatus("Select tool.");
                break;
            case Tool::Move:
                setStatus("Move tool - drag in the Top view or use the gizmo axes in 3D.");
                break;
            case Tool::Rotate:
                setStatus("Rotate tool - drag a gizmo ring in the 3D view.");
                break;
            }
        }
        if (active) {
            ImGui::PopStyleColor(3);
        }
        tooltipText(tooltip);
    };
    toolButton("Select", Tool::Select, "Select brushes and faces (V)");
    ImGui::SameLine();
    toolButton("Box", Tool::Box, "Draw a new brush in the Top view (B)");
    ImGui::SameLine();
    toolButton("Move", Tool::Move, "Move the selected brush with the 3D gizmo (M)");
    ImGui::SameLine();
    toolButton("Rotate", Tool::Rotate, "Rotate the selected brush with the 3D gizmo (R)");

    ImGui::SameLine(0.0f, S(14.0f));
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Snap");
    ImGui::SameLine(0.0f, S(6.0f));
    static const char* kSnapLabels = "1\0" "2\0" "4\0" "8\0" "16\0" "32\0" "64\0" "128\0";
    static const float kSnapValues[] = {1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f, 64.0f, 128.0f};
    int snapIndex = 4;
    for (int i = 0; i < 8; ++i) {
        if (std::fabs(kSnapValues[i] - snap_) < 0.01f) {
            snapIndex = i;
            break;
        }
    }
    ImGui::SetNextItemWidth(S(62.0f));
    if (ImGui::Combo("##snap", &snapIndex, kSnapLabels)) {
        snap_ = kSnapValues[std::clamp(snapIndex, 0, 7)];
    }
    tooltipText("Grid snap in world units");

    toolbarSeparator();

    const TextureAsset* activeTexture = textures_.findForFace(activeTextureName_);
    if (activeTexture == nullptr) {
        activeTexture = &textures_.bareTexture();
    }
    if (activeTexture != nullptr && activeTexture->glTexture != 0) {
        const ImVec2 thumbnailMin = ImGui::GetCursorScreenPos();
        const ImVec2 thumbnailMax(thumbnailMin.x + S(26.0f), thumbnailMin.y + S(26.0f));
        ImGui::Dummy(ImVec2(S(26.0f), S(26.0f)));
        drawTexturePreview(ImGui::GetWindowDrawList(), *activeTexture, thumbnailMin,
                           thumbnailMax, S(3.0f));
        ImGui::GetWindowDrawList()->AddRect(thumbnailMin, thumbnailMax, theme::borderU32,
                                            S(3.0f));
        ImGui::SameLine(0.0f, S(7.0f));
        ImGui::BeginGroup();
        ImGui::TextDisabled("Active texture");
        ImGui::PushStyleColor(ImGuiCol_Text, theme::accent());
        ImGui::TextUnformatted(activeTexture->bare ? "Bare" : activeTexture->name.c_str());
        ImGui::PopStyleColor();
        ImGui::EndGroup();
    }

    std::string documentLabel = map_.displayName();
    if (map_.modified) {
        documentLabel += " *";
    }
    const float documentWidth = ImGui::CalcTextSize(documentLabel.c_str()).x;
    const float targetX = windowWidth - documentWidth - S(18.0f);
    if (targetX > ImGui::GetCursorPosX() + S(20.0f)) {
        ImGui::SameLine();
        ImGui::SetCursorPosX(targetX);
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text,
                              map_.modified ? theme::accent()
                                            : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextUnformatted(documentLabel.c_str());
        ImGui::PopStyleColor();
    }

    const ImVec2 windowPos = ImGui::GetWindowPos();
    const ImVec2 windowSize = ImGui::GetWindowSize();
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(windowPos.x, windowPos.y + windowSize.y - 1.0f),
        ImVec2(windowPos.x + windowSize.x, windowPos.y + windowSize.y - 1.0f),
        IM_COL32(42, 49, 59, 255), 1.0f);
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void App::drawLeftPanel(float x, float y, float width, float height) {
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.098f, 0.114f, 0.133f, 1.0f));
    ImGui::Begin("##left_panel", nullptr,
                 kFixedWindowFlags | ImGuiWindowFlags_NoBringToFrontOnFocus);

    drawSectionHeader("BRUSH CREATION");
    ImGui::TextDisabled("Tool");
    ImGui::SameLine();
    const char* toolLabel = "Select";
    switch (tool_) {
    case Tool::Select:
        toolLabel = "Select";
        break;
    case Tool::Box:
        toolLabel = "Box";
        break;
    case Tool::Move:
        toolLabel = "Move";
        break;
    case Tool::Rotate:
        toolLabel = "Rotate";
        break;
    }
    ImGui::TextUnformatted(toolLabel);

    if (ImGui::BeginTable("##brush_dimensions", 2,
                          ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoSavedSettings)) {
        auto dimensionField = [](const char* label, const char* id, float* value) {
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", label);
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputFloat(id, value, 8.0f, 64.0f, "%.0f");
        };
        ImGui::TableNextRow();
        dimensionField("Width (X)", "##brush_width", &brushWidth_);
        dimensionField("Depth (Y)", "##brush_depth", &brushDepth_);
        ImGui::TableNextRow();
        dimensionField("Height (Z)", "##brush_height", &brushHeight_);
        dimensionField("Base Z", "##brush_base", &brushBaseZ_);
        ImGui::EndTable();
    }
    brushWidth_ = std::max(1.0f, brushWidth_);
    brushDepth_ = std::max(1.0f, brushDepth_);
    brushHeight_ = std::max(1.0f, brushHeight_);

    const float fullWidth = ImGui::GetContentRegionAvail().x;
    if (accentButton("Create box at view center", ImVec2(fullWidth, S(28.0f)))) {
        createBoxFromFields();
    }
    tooltipText("Uses the current Top view center and the dimensions above");
    if (ImGui::Button("Create patch at view center", ImVec2(fullWidth, S(26.0f)))) {
        createPatchFromFields();
    }
    tooltipText("Creates a 3x3 Bezier patch with Width/Depth/Base Z and the active texture");
    if (ImGui::Button("Spawn entity...", ImVec2(fullWidth, S(28.0f)))) {
        openSpawnEntityDialog();
    }
    tooltipText("Type any entity class name, or pick a Half-Life / Quake template (Ctrl+E)");

    wrappedMuted("Tip: pick Box in the toolbar and drag directly in the Top view. "
                 "A new brush inherits the active texture. Use Move (M) or Rotate (R) "
                 "for 3D gizmos.");

    ImGui::Checkbox("Auto-fit texture on apply", &autoFitTextures_);
    tooltipText("Scale U/V so the texture covers the selected face or brush");

    ImGui::Spacing();
    drawSectionHeader("ACTIVE TEXTURE");
    const TextureAsset* activeTexture = textures_.findForFace(activeTextureName_);
    if (activeTexture == nullptr) {
        activeTexture = &textures_.bareTexture();
    }
    if (activeTexture != nullptr) {
        const ImVec2 previewMin = ImGui::GetCursorScreenPos();
        const float previewSize = S(56.0f);
        const ImVec2 previewMax(previewMin.x + previewSize, previewMin.y + previewSize);
        ImGui::Dummy(ImVec2(previewSize, previewSize));
        drawTexturePreview(ImGui::GetWindowDrawList(), *activeTexture, previewMin,
                           previewMax, S(4.0f));
        ImGui::GetWindowDrawList()->AddRect(previewMin, previewMax, theme::borderU32,
                                            S(4.0f));
        ImGui::SameLine(0.0f, S(10.0f));
        ImGui::BeginGroup();
        ImGui::PushStyleColor(ImGuiCol_Text, theme::accent());
        ImGui::TextWrapped("%s", activeTexture->bare ? "Bare / untextured"
                                                     : activeTexture->name.c_str());
        ImGui::PopStyleColor();
        if (!activeTexture->bare) {
            ImGui::TextDisabled("%d x %d px", activeTexture->width, activeTexture->height);
        } else {
            ImGui::TextDisabled("Pick a texture in the panel");
        }
        ImGui::EndGroup();
    }
    if (ImGui::Button("Import textures...", ImVec2(fullWidth, 0.0f))) {
        importTexturesWithDialog();
    }

    ImGui::Spacing();
    drawSectionHeader("MAP");
    if (ImGui::BeginTable("##map_stats", 2, ImGuiTableFlags_SizingStretchProp)) {
        auto statRow = [](const char* label, const std::string& value) {
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", label);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(value.c_str());
        };
        statRow("Format", map_.sourceFormat);
        statRow("Brushes", std::to_string(map_.brushes.size()));
        statRow("Patches", std::to_string(map_.patches.size()));
        statRow("Faces", [&]() {
            size_t faces = 0;
            for (const Brush& brush : map_.brushes) {
                faces += brush.faces.size();
            }
            return std::to_string(faces);
        }());
        statRow("Entities", std::to_string(map_.entities.size()));
        statRow("Textures", std::to_string(textureCount()));
        ImGui::EndTable();
    }
    size_t invalidBrushes = 0;
    for (const Brush& brush : map_.brushes) {
        if (!brush.valid) {
            ++invalidBrushes;
        }
    }
    if (invalidBrushes > 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kWarningU32));
        ImGui::TextWrapped("%zu brush(es) have invalid or incomplete geometry.",
                           invalidBrushes);
        ImGui::PopStyleColor();
    }
    size_t invalidPatches = 0;
    for (const Patch& patch : map_.patches) {
        if (!patch.valid) {
            ++invalidPatches;
        }
    }
    if (invalidPatches > 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kWarningU32));
        ImGui::TextWrapped("%zu patch(es) have invalid control grids.", invalidPatches);
        ImGui::PopStyleColor();
    }

    ImGui::Spacing();
    if (ImGui::Button("Open textures folder", ImVec2(fullWidth, 0.0f))) {
        showInExplorer(textures_.textureFolder());
    }
    if (!map_.filePath.empty()) {
        const std::string path = pathToUtf8(map_.filePath);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(path.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", path.c_str());
        }
    }

    const ImVec2 windowPos = ImGui::GetWindowPos();
    const ImVec2 windowSize = ImGui::GetWindowSize();
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(windowPos.x + windowSize.x - 1.0f, windowPos.y),
        ImVec2(windowPos.x + windowSize.x - 1.0f, windowPos.y + windowSize.y),
        theme::borderU32, 1.0f);
    ImGui::End();
    ImGui::PopStyleColor();
}

void App::drawRightPanel(float x, float y, float width, float height) {
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.098f, 0.114f, 0.133f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(10.0f), S(9.0f)));
    ImGui::Begin("##right_panel", nullptr, kPanelFlags);

    const float available = ImGui::GetContentRegionAvail().y;
    float textureSectionHeight = std::max(S(260.0f), available * 0.48f);
    textureSectionHeight =
        std::min(textureSectionHeight, std::max(S(190.0f), available - S(190.0f)));
    drawTextureBrowser(textureSectionHeight);

    ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
    const float remaining = ImGui::GetContentRegionAvail().y;
    drawPropertiesPanel(remaining);

    const ImVec2 windowPos = ImGui::GetWindowPos();
    const ImVec2 windowSize = ImGui::GetWindowSize();
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(windowPos.x, windowPos.y), ImVec2(windowPos.x, windowPos.y + windowSize.y),
        theme::borderU32, 1.0f);
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

int App::textureCount() const {
    return static_cast<int>(textures_.textures().size());
}

void App::setStatus(const std::string& text, ToastKind kind) {
    statusText_ = text;
    statusKind_ = kind;
}

void App::showError(const std::string& title, const std::string& message) {
    errorTitle_ = title;
    errorMessage_ = message;
    requestErrorPopup_ = true;
    setStatus(title, ToastKind::Error);
}

void App::updateWindowStatusFromMap() {
    if (map_.brushes.empty() && map_.patches.empty()) {
        setStatus("Empty map. Drag a box in the Top view to get started.");
    }
}

void App::createBoxFromFields() {
    const Vec2 center = snapPoint(view2DCenter_);
    const Vec3 minimum{center.x - brushWidth_ * 0.5f, center.y - brushDepth_ * 0.5f,
                       brushBaseZ_};
    const Vec3 maximum{minimum.x + brushWidth_, minimum.y + brushDepth_,
                       minimum.z + brushHeight_};
    createBox(minimum, maximum);
}

void App::createPatchFromFields() {
    const Vec2 center = snapPoint(view2DCenter_);
    const float halfWidth = std::max(brushWidth_, 1.0f) * 0.5f;
    const float halfDepth = std::max(brushDepth_, 1.0f) * 0.5f;
    const TextureAsset* activeTexture = textures_.findForFace(activeTextureName_);
    if (activeTexture == nullptr) {
        activeTexture = &textures_.bareTexture();
    }
    const float textureWidth = static_cast<float>(std::max(activeTexture->width, 1));
    const float textureHeight = static_cast<float>(std::max(activeTexture->height, 1));
    const std::string textureName =
        activeTexture->bare ? kUnassignedTexture : activeTexture->name;

    Patch patch;
    patch.texture = textureName;
    patch.width = 3;
    patch.height = 3;
    patch.points.assign(3, std::vector<PatchControlPoint>(3));
    for (int row = 0; row < 3; ++row) {
        const float v = static_cast<float>(row) / 2.0f;
        for (int col = 0; col < 3; ++col) {
            const float u = static_cast<float>(col) / 2.0f;
            PatchControlPoint& point = patch.points[static_cast<size_t>(row)][static_cast<size_t>(col)];
            point.position = {center.x + (u * 2.0f - 1.0f) * halfWidth,
                              center.y + (v * 2.0f - 1.0f) * halfDepth, brushBaseZ_};
            point.u = u * textureWidth;
            point.v = v * textureHeight;
        }
    }
    beginEdit("Create patch");
    Patch& added = map_.addPatch(std::move(patch), map_.worldEntityId());
    map_.modified = true;
    selectPatch(added.id);
    setStatus("Created patch #" + std::to_string(added.id) + " with " +
                  (activeTexture->bare ? std::string("no texture") : activeTexture->name) + ".",
              ToastKind::Success);
}

void App::createBox(const Vec3& minimum, const Vec3& maximum) {
    const Vec3 size = maximum - minimum;
    if (size.x < 0.1f || size.y < 0.1f || size.z < 0.1f) {
        setStatus("Box dimensions are too small.", ToastKind::Error);
        return;
    }

    const TextureAsset* activeTexture = textures_.findForFace(activeTextureName_);
    if (activeTexture == nullptr) {
        activeTexture = &textures_.bareTexture();
    }
    const std::string textureName =
        activeTexture->bare ? kUnassignedTexture : activeTexture->name;

    beginEdit("Create brush");
    int entityId = map_.worldEntityId();
    Brush brush = makeBoxBrush(minimum, maximum, entityId, textureName);
    Brush& added = map_.addBrush(std::move(brush), entityId);

    if (autoFitTextures_ || (activeTexture != nullptr && activeTexture->bare)) {
        for (Face& face : added.faces) {
            fitTextureToFace(face, activeTexture->width, activeTexture->height);
        }
    }

    map_.modified = true;
    selectBrush(added.id, -1);
    setStatus("Created brush #" + std::to_string(added.id) + " with " +
              (activeTexture->bare ? std::string("no texture") : activeTexture->name) + ".",
              ToastKind::Success);
    hoveredBrush2D_ = 0;
}

void App::duplicateSelectedBrush() {
    if (Patch* selectedPatch = map_.patchById(selectedPatchId_)) {
        beginEdit("Duplicate patch");
        Patch* duplicate = map_.duplicatePatch(selectedPatch->id, Vec3{snap_, snap_, 0.0f});
        if (duplicate == nullptr) {
            discardPendingEdit();
            return;
        }
        map_.modified = true;
        selectPatch(duplicate->id);
        setStatus("Duplicated patch #" + std::to_string(duplicate->id) + ".", ToastKind::Success);
        return;
    }
    Brush* selected = map_.brushById(selectedBrushId_);
    if (selected == nullptr) {
        setStatus("Select a brush or patch first.", ToastKind::Error);
        return;
    }
    beginEdit("Duplicate brush");
    Brush* duplicate = map_.duplicateBrush(selected->id, Vec3{snap_, snap_, 0.0f});
    if (duplicate == nullptr) {
        discardPendingEdit();
        return;
    }
    map_.modified = true;
    selectBrush(duplicate->id, -1);
    setStatus("Duplicated brush #" + std::to_string(duplicate->id) + ".", ToastKind::Success);
}

void App::deleteSelectedBrush() {
    if (selectedBrushId_ == 0) {
        setStatus("Select a brush first.", ToastKind::Error);
        return;
    }
    const int removedId = selectedBrushId_;
    beginEdit("Delete brush");
    map_.removeBrush(removedId);
    clearSelection();
    map_.modified = true;
    setStatus("Deleted brush #" + std::to_string(removedId) + ".");
}

void App::deleteSelection() {
    Entity* entity = map_.entityById(selectedEntityId_);
    if (entity != nullptr) {
        const int removedId = entity->id;
        const std::string className = entity->classname();
        beginEdit("Delete entity");
        if (!map_.removeEntity(removedId)) {
            discardPendingEdit();
            setStatus("Could not delete entity #" + std::to_string(removedId) + ".",
                      ToastKind::Error);
            return;
        }
        map_.modified = true;
        clearSelection();
        hoveredEntityId_ = 0;
        hoveredEntity2D_ = 0;
        setStatus("Deleted entity #" + std::to_string(removedId) +
                      (className.empty() ? std::string() : " (" + className + ")") + ".");
        return;
    }
    if (Patch* patch = map_.patchById(selectedPatchId_)) {
        const int removedId = patch->id;
        beginEdit("Delete patch");
        if (!map_.removePatch(removedId)) {
            discardPendingEdit();
            setStatus("Could not delete patch #" + std::to_string(removedId) + ".",
                      ToastKind::Error);
            return;
        }
        map_.modified = true;
        clearSelection();
        hoveredPatchId_ = 0;
        hoveredPatch2D_ = 0;
        setStatus("Deleted patch #" + std::to_string(removedId) + ".");
        return;
    }
    deleteSelectedBrush();
}

void App::openSpawnEntityDialog() {
    const Vec2 center = snapPoint(view2DCenter_);
    spawnOrigin_[0] = center.x;
    spawnOrigin_[1] = center.y;
    spawnOrigin_[2] = brushBaseZ_;
    spawnEntityError_.clear();
    spawnEntityPopupRequest_ = true;
}

bool App::spawnEntityFromDialog() {
    const std::string className = trimCopy(spawnClassName_);
    if (className.empty()) {
        spawnEntityError_ =
            "Enter a point entity class name, for example info_player_start or light.";
        setStatus("Entity class name is empty.", ToastKind::Error);
        return false;
    }
    if (!isValidClassName(className)) {
        spawnEntityError_ =
            "The class name cannot contain spaces, quotes, braces or control characters.";
        setStatus("Invalid entity class name.", ToastKind::Error);
        return false;
    }
    if (lowerCopy(className) == "worldspawn") {
        spawnEntityError_ = "worldspawn already exists. Enter a point entity class name.";
        setStatus("worldspawn cannot be spawned as a second entity.", ToastKind::Error);
        return false;
    }
    const Vec3 origin{spawnOrigin_[0], spawnOrigin_[1], spawnOrigin_[2]};
    if (!isFinite(origin)) {
        spawnEntityError_ = "Origin coordinates must be finite numbers.";
        setStatus("Invalid entity origin.", ToastKind::Error);
        return false;
    }

    beginEdit("Spawn entity");
    Entity entity;
    entity.setProperty("classname", className);
    setEntityOrigin(entity, origin);
    Entity& added = map_.addEntity(std::move(entity));
    const int addedId = added.id;
    map_.modified = true;
    selectEntity(addedId);
    hoveredEntityId_ = 0;
    hoveredEntity2D_ = 0;
    hoveredBrush2D_ = 0;
    spawnEntityError_.clear();
    setStatus("Spawned " + className + " #" + std::to_string(addedId) + " at " +
                  formatOriginLabel(origin) + ".",
              ToastKind::Success);
    return true;
}

void App::applyActiveTexture(bool allFaces) {
    const TextureAsset* activeTexture = textures_.findForFace(activeTextureName_);
    if (activeTexture == nullptr) {
        activeTexture = &textures_.bareTexture();
    }
    const std::string textureName =
        activeTexture->bare ? kUnassignedTexture : activeTexture->name;

    if (Patch* patch = map_.patchById(selectedPatchId_)) {
        beginEdit("Apply texture to patch");
        patch->texture = textureName;
        if (autoFitTextures_ || activeTexture->bare) {
            fitPatchTexture(*patch, activeTexture->width, activeTexture->height);
        }
        map_.modified = true;
        setStatus("Applied " +
                      (activeTexture->bare ? std::string("bare texture")
                                           : activeTexture->name) +
                      " to patch #" + std::to_string(patch->id) + ".",
                  ToastKind::Success);
        return;
    }

    Brush* brush = map_.brushById(selectedBrushId_);
    if (brush == nullptr) {
        setStatus("Select a brush, face or patch first.", ToastKind::Error);
        return;
    }

    beginEdit("Apply texture");
    int applied = 0;
    if (!allFaces && selectedFace_ >= 0 &&
        selectedFace_ < static_cast<int>(brush->faces.size())) {
        Face& face = brush->faces[selectedFace_];
        face.texture = textureName;
        if (autoFitTextures_ || activeTexture->bare) {
            fitTextureToFace(face, activeTexture->width, activeTexture->height);
        }
        ++applied;
    } else {
        for (Face& face : brush->faces) {
            face.texture = textureName;
            if (autoFitTextures_ || activeTexture->bare) {
                fitTextureToFace(face, activeTexture->width, activeTexture->height);
            }
            ++applied;
        }
        if (!allFaces && selectedFace_ < 0) {
            // The button semantics are "current scope": whole brush when no
            // face is selected.
            allFaces = true;
        }
    }

    if (applied == 0) {
        discardPendingEdit();
        setStatus("No face to apply the texture to.", ToastKind::Error);
        return;
    }
    map_.modified = true;
    setStatus("Applied " +
                  (activeTexture->bare ? std::string("bare texture")
                                       : activeTexture->name) +
                  " to " + std::to_string(applied) +
                  (applied == 1 ? " face." : " faces."),
              ToastKind::Success);
}

void App::setSelectionBare(bool allFaces) {
    if (Patch* patch = map_.patchById(selectedPatchId_)) {
        beginEdit("Remove patch texture");
        patch->texture = kUnassignedTexture;
        map_.modified = true;
        setStatus("Removed texture from patch #" + std::to_string(patch->id) + ".");
        return;
    }
    Brush* brush = map_.brushById(selectedBrushId_);
    if (brush == nullptr) {
        return;
    }
    beginEdit("Remove texture");
    int applied = 0;
    if (!allFaces && selectedFace_ >= 0 &&
        selectedFace_ < static_cast<int>(brush->faces.size())) {
        brush->faces[selectedFace_].texture = kUnassignedTexture;
        ++applied;
    } else {
        for (Face& face : brush->faces) {
            face.texture = kUnassignedTexture;
            ++applied;
        }
    }
    if (applied > 0) {
        map_.modified = true;
        setStatus("Removed texture from " + std::to_string(applied) + " face(s).");
    } else {
        discardPendingEdit();
    }
}

void App::fitSelectedFaces(bool allFaces) {
    if (Patch* patch = map_.patchById(selectedPatchId_)) {
        const TextureAsset& texture = textures_.resolve(patch->texture);
        beginEdit("Fit patch texture");
        fitPatchTexture(*patch, texture.width, texture.height);
        map_.modified = true;
        setStatus("Patch texture fitted on patch #" + std::to_string(patch->id) + ".");
        return;
    }
    Brush* brush = map_.brushById(selectedBrushId_);
    if (brush == nullptr) {
        return;
    }
    beginEdit("Fit texture");
    int fitted = 0;
    auto fitFace = [&](Face& face) {
        const TextureAsset& texture = textures_.resolve(face.texture);
        fitTextureToFace(face, texture.width, texture.height);
        ++fitted;
    };
    if (!allFaces && selectedFace_ >= 0 &&
        selectedFace_ < static_cast<int>(brush->faces.size())) {
        fitFace(brush->faces[selectedFace_]);
    } else {
        for (Face& face : brush->faces) {
            fitFace(face);
        }
    }
    if (fitted > 0) {
        map_.modified = true;
        setStatus("Texture alignment fitted on " + std::to_string(fitted) + " face(s).");
    } else {
        discardPendingEdit();
    }
}

void App::setActiveTexture(const std::string& name) {
    activeTextureName_ = name;
    const TextureAsset* texture = textures_.findForFace(activeTextureName_);
    if (texture != nullptr) {
        setStatus("Active texture: " +
                  (texture->bare ? std::string("Bare") : texture->name));
    }
}

void App::selectBrush(int brushId, int faceIndex) {
    selectedBrushId_ = brushId;
    selectedFace_ = faceIndex;
    selectedEntityId_ = 0;
    selectedPatchId_ = 0;
    entityEditId_ = 0;
    entityEditHistoryPushed_ = false;
    entityOriginEditActive_ = false;
    patchEditHistoryPushed_ = false;
    validateSelectedFace();
}

void App::selectEntity(int entityId) {
    if (map_.entityById(entityId) == nullptr) {
        clearSelection();
        return;
    }
    selectedEntityId_ = entityId;
    selectedBrushId_ = 0;
    selectedFace_ = -1;
    selectedPatchId_ = 0;
    entityEditId_ = 0;
    entityEditHistoryPushed_ = false;
    entityOriginEditActive_ = false;
    patchEditHistoryPushed_ = false;
}

void App::selectPatch(int patchId) {
    if (map_.patchById(patchId) == nullptr) {
        clearSelection();
        return;
    }
    selectedPatchId_ = patchId;
    selectedBrushId_ = 0;
    selectedFace_ = -1;
    selectedEntityId_ = 0;
    entityEditId_ = 0;
    entityEditHistoryPushed_ = false;
    entityOriginEditActive_ = false;
    patchEditHistoryPushed_ = false;
}

void App::clearSelection() {
    selectedBrushId_ = 0;
    selectedFace_ = -1;
    selectedEntityId_ = 0;
    selectedPatchId_ = 0;
    entityEditId_ = 0;
    entityEditHistoryPushed_ = false;
    entityOriginEditActive_ = false;
    patchEditHistoryPushed_ = false;
}

bool App::isPointEntity(const Entity& entity) const {
    const Entity* world = map_.worldEntity();
    if (world != nullptr && world->id == entity.id) {
        return false;
    }
    if (map_.entityHasBrushes(entity.id) || map_.entityHasPatches(entity.id)) {
        return false;
    }
    Vec3 origin;
    return parseEntityOrigin(entity, origin);
}

bool App::entityOriginForDisplay(const Entity& entity, Vec3& origin) const {
    return entityPivot(map_, entity, origin);
}

void App::createBrushEntityFromSelection() {
    const int brushId = selectedBrushId_;
    const Brush* brush = map_.brushById(brushId);
    if (brush == nullptr) {
        setStatus("Select a brush first.", ToastKind::Error);
        return;
    }
    Vec3 origin{0.0f, 0.0f, 0.0f};
    if (brush->bounds.valid()) {
        origin = brush->bounds.center();
    }
    beginEdit("Create brush entity");
    Entity entity;
    entity.setProperty("classname", "func_wall");
    setEntityOrigin(entity, origin);
    Entity& added = map_.addEntity(std::move(entity));
    const int entityId = added.id;
    if (Brush* target = map_.brushById(brushId)) {
        target->entityId = entityId;
    }
    map_.modified = true;
    selectEntity(entityId);
    setStatus("Created brush entity func_wall #" + std::to_string(entityId) + ".",
              ToastKind::Success);
}

void App::moveSelectedBrushToWorld() {
    const int brushId = selectedBrushId_;
    Brush* brush = map_.brushById(brushId);
    if (brush == nullptr) {
        setStatus("Select a brush first.", ToastKind::Error);
        return;
    }
    if (brush->entityId == map_.worldEntityId()) {
        setStatus("The brush already belongs to worldspawn.");
        return;
    }
    const int previousEntityId = brush->entityId;
    beginEdit("Move brush to worldspawn");
    if (Brush* target = map_.brushById(brushId)) {
        target->entityId = map_.worldEntityId();
    }
    if (previousEntityId != map_.worldEntityId() &&
        !map_.entityHasBrushes(previousEntityId) && !map_.entityHasPatches(previousEntityId)) {
        map_.removeEntity(previousEntityId);
    }
    map_.modified = true;
    selectBrush(brushId, selectedFace_);
    setStatus("Moved brush #" + std::to_string(brushId) + " to worldspawn.",
              ToastKind::Success);
}

void App::validateSelectedFace() {
    Brush* brush = map_.brushById(selectedBrushId_);
    if (brush == nullptr) {
        selectedBrushId_ = 0;
        selectedFace_ = -1;
        return;
    }
    if (selectedFace_ < -1 || selectedFace_ >= static_cast<int>(brush->faces.size())) {
        selectedFace_ = -1;
    }
}

App::DocumentDelta App::computeDocumentDelta(const MapDocument& before,
                                             const MapDocument& after) const {
    DocumentDelta delta;
    delta.beforeNextBrushId = before.nextBrushId;
    delta.afterNextBrushId = after.nextBrushId;
    delta.beforeNextPatchId = before.nextPatchId;
    delta.afterNextPatchId = after.nextPatchId;
    delta.beforeNextEntityId = before.nextEntityId;
    delta.afterNextEntityId = after.nextEntityId;
    delta.beforeSourceFormat = before.sourceFormat;
    delta.afterSourceFormat = after.sourceFormat;

    auto diffCollection = [](const auto& oldItems, const auto& newItems, auto& changes) {
        using Change = typename std::decay_t<decltype(changes)>::value_type;
        using Item = std::decay_t<decltype(std::declval<Change>().before)>;
        for (size_t i = 0; i < oldItems.size(); ++i) {
            const int id = oldItems[i].id;
            const auto it = std::find_if(newItems.begin(), newItems.end(),
                                         [id](const Item& item) { return item.id == id; });
            if (it == newItems.end()) {
                Change change;
                change.beforeIndex = static_cast<int>(i);
                change.hasBefore = true;
                change.before = oldItems[i];
                changes.push_back(std::move(change));
            } else if (!(oldItems[i] == *it)) {
                Change change;
                change.beforeIndex = static_cast<int>(i);
                change.afterIndex = static_cast<int>(it - newItems.begin());
                change.hasBefore = true;
                change.hasAfter = true;
                change.before = oldItems[i];
                change.after = *it;
                changes.push_back(std::move(change));
            }
        }
        for (size_t i = 0; i < newItems.size(); ++i) {
            const int id = newItems[i].id;
            const auto it = std::find_if(oldItems.begin(), oldItems.end(),
                                         [id](const Item& item) { return item.id == id; });
            if (it == oldItems.end()) {
                Change change;
                change.afterIndex = static_cast<int>(i);
                change.hasAfter = true;
                change.after = newItems[i];
                changes.push_back(std::move(change));
            }
        }
    };
    diffCollection(before.entities, after.entities, delta.entities);
    diffCollection(before.brushes, after.brushes, delta.brushes);
    diffCollection(before.patches, after.patches, delta.patches);
    return delta;
}

void App::applyDocumentDelta(MapDocument& document, const DocumentDelta& delta,
                             bool forward) const {
    auto applyCollection = [forward](auto& items, const auto& changes) {
        using Change = typename std::decay_t<decltype(changes)>::value_type;
        using Item = std::decay_t<decltype(std::declval<Change>().before)>;
        for (const Change& change : changes) {
            if (!change.hasBefore || !change.hasAfter) {
                continue;
            }
            const int id = change.after.id;
            for (Item& item : items) {
                if (item.id == id) {
                    item = forward ? change.after : change.before;
                    break;
                }
            }
        }
        for (const Change& change : changes) {
            const bool remove = forward ? (change.hasBefore && !change.hasAfter)
                                        : (change.hasAfter && !change.hasBefore);
            if (!remove) {
                continue;
            }
            const int id = forward ? change.before.id : change.after.id;
            items.erase(std::remove_if(items.begin(), items.end(),
                                       [id](const Item& item) { return item.id == id; }),
                        items.end());
        }
        std::vector<const Change*> inserts;
        for (const Change& change : changes) {
            const bool insert = forward ? (!change.hasBefore && change.hasAfter)
                                        : (change.hasBefore && !change.hasAfter);
            if (insert) {
                inserts.push_back(&change);
            }
        }
        std::sort(inserts.begin(), inserts.end(), [forward](const Change* a, const Change* b) {
            return (forward ? a->afterIndex : a->beforeIndex) <
                   (forward ? b->afterIndex : b->beforeIndex);
        });
        for (const Change* change : inserts) {
            const int requested = forward ? change->afterIndex : change->beforeIndex;
            const int index = std::clamp(requested, 0, static_cast<int>(items.size()));
            items.insert(items.begin() + index, forward ? change->after : change->before);
        }
    };
    applyCollection(document.entities, delta.entities);
    applyCollection(document.brushes, delta.brushes);
    applyCollection(document.patches, delta.patches);
    document.nextBrushId = forward ? delta.afterNextBrushId : delta.beforeNextBrushId;
    document.nextPatchId = forward ? delta.afterNextPatchId : delta.beforeNextPatchId;
    document.nextEntityId = forward ? delta.afterNextEntityId : delta.beforeNextEntityId;
    document.sourceFormat = forward ? delta.afterSourceFormat : delta.beforeSourceFormat;
}

void App::captureSelection(HistoryEntry& entry) const {
    entry.selectedBrushId = selectedBrushId_;
    entry.selectedFace = selectedFace_;
    entry.selectedEntityId = selectedEntityId_;
    entry.selectedPatchId = selectedPatchId_;
}

void App::restoreSelection(const HistoryEntry& entry) {
    selectedBrushId_ = entry.selectedBrushId;
    selectedFace_ = entry.selectedFace;
    selectedEntityId_ = entry.selectedEntityId;
    selectedPatchId_ = entry.selectedPatchId;
    entityEditId_ = 0;
    entityEditHistoryPushed_ = false;
    entityOriginEditActive_ = false;
    patchEditHistoryPushed_ = false;
    hoveredBrushId_ = 0;
    hoveredFace_ = -1;
    hoveredBrush2D_ = 0;
    hoveredEntityId_ = 0;
    hoveredEntity2D_ = 0;
    hoveredPatchId_ = 0;
    hoveredPatch2D_ = 0;
    updateSelectionValidity();
}

void App::finalizePendingEdit() {
    if (!activeEditBefore_.has_value()) {
        return;
    }
    if (!undoStack_.empty() && undoStack_.back().pending) {
        auto delta =
            std::make_shared<DocumentDelta>(computeDocumentDelta(*activeEditBefore_, map_));
        const bool empty =
            delta->entities.empty() && delta->brushes.empty() && delta->patches.empty() &&
            delta->beforeNextBrushId == delta->afterNextBrushId &&
            delta->beforeNextPatchId == delta->afterNextPatchId &&
            delta->beforeNextEntityId == delta->afterNextEntityId &&
            delta->beforeSourceFormat == delta->afterSourceFormat;
        if (empty) {
            undoStack_.pop_back();
        } else {
            HistoryEntry& entry = undoStack_.back();
            entry.delta = std::move(delta);
            entry.forward = false;
            entry.pending = false;
        }
    }
    activeEditBefore_.reset();
}

void App::discardPendingEdit() {
    activeEditBefore_.reset();
    if (!undoStack_.empty() && undoStack_.back().pending) {
        undoStack_.pop_back();
    }
}

void App::beginEdit(const std::string& label) {
    finalizePendingEdit();

    HistoryEntry entry;
    entry.pending = true;
    entry.forward = false;
    entry.label = label.empty() ? std::string("Edit") : label;
    captureSelection(entry);
    undoStack_.push_back(std::move(entry));
    activeEditBefore_ = map_;
    redoStack_.clear();
}

void App::undo() {
    if (cancelActiveTransforms()) {
        setStatus("Cancelled the active drag.");
        return;
    }
    finalizePendingEdit();
    if (undoStack_.empty()) {
        setStatus("Nothing to undo.");
        return;
    }

    HistoryEntry entry = std::move(undoStack_.back());
    undoStack_.pop_back();
    const std::string label = entry.label;
    HistoryEntry redoEntry;
    redoEntry.delta = entry.delta;
    redoEntry.forward = true;
    redoEntry.label = label;
    captureSelection(redoEntry);
    redoStack_.push_back(std::move(redoEntry));

    if (entry.delta != nullptr) {
        applyDocumentDelta(map_, *entry.delta, false);
    }
    restoreSelection(entry);
    refreshModifiedFlag();
    setStatus("Undo: " + label + ".");
}

void App::redo() {
    if (cancelActiveTransforms()) {
        setStatus("Cancelled the active drag.");
        return;
    }
    finalizePendingEdit();
    if (redoStack_.empty()) {
        setStatus("Nothing to redo.");
        return;
    }

    HistoryEntry entry = std::move(redoStack_.back());
    redoStack_.pop_back();
    const std::string label = entry.label;
    HistoryEntry undoEntry;
    undoEntry.delta = entry.delta;
    undoEntry.forward = false;
    undoEntry.label = label;
    captureSelection(undoEntry);
    undoStack_.push_back(std::move(undoEntry));

    if (entry.delta != nullptr) {
        applyDocumentDelta(map_, *entry.delta, true);
    }
    restoreSelection(entry);
    refreshModifiedFlag();
    setStatus("Redo: " + label + ".");
}

void App::resetHistory() {
    activeEditBefore_.reset();
    undoStack_.clear();
    redoStack_.clear();
    savedMapText_ = saveMapToString(map_);
    savedStateValid_ = true;
    map_.modified = false;
}

void App::refreshModifiedFlag() {
    map_.modified = !savedStateValid_ || saveMapToString(map_) != savedMapText_;
}

void App::requestAction(PendingAction action) {
    if (action == PendingAction::None || wantsQuit_) {
        return;
    }
    if (map_.modified) {
        pendingAction_ = action;
        requestUnsavedPopup_ = true;
        return;
    }
    executeAction(action);
}

void App::executeAction(PendingAction action) {
    switch (action) {
    case PendingAction::NewMap:
        newMap();
        break;
    case PendingAction::OpenMap:
        openMapWithDialog();
        break;
    case PendingAction::Quit:
        wantsQuit_ = true;
        break;
    case PendingAction::None:
        break;
    }
}

void App::newMap() {
    cancelActiveTransforms();
    map_.newDocument();
    clearSelection();
    hoveredBrushId_ = 0;
    hoveredFace_ = -1;
    hoveredBrush2D_ = 0;
    hoveredEntityId_ = 0;
    hoveredEntity2D_ = 0;
    hoveredPatchId_ = 0;
    hoveredPatch2D_ = 0;
    boxDragActive_ = false;
    moveActive_ = false;
    selectedFace_ = -1;
    resetHistory();
    frameAll(true);
    setStatus("New map created. Drag a box in the Top view to begin.");
}

void App::openMapWithDialog() {
    const auto path = showOpenMapDialog(windowHandle_);
    if (!path.has_value()) {
        return;
    }
    openMapPath(*path);
}

bool App::openMapPath(const std::filesystem::path& path) {
    MapParseResult result = loadMapFile(path);
    if (!result.ok) {
        showError("Could not open map", pathToUtf8(path) + "\n\n" + result.error);
        return false;
    }

    cancelActiveTransforms();
    map_ = std::move(result.document);
    clearSelection();
    hoveredBrushId_ = 0;
    hoveredFace_ = -1;
    hoveredBrush2D_ = 0;
    hoveredEntityId_ = 0;
    hoveredEntity2D_ = 0;
    hoveredPatchId_ = 0;
    hoveredPatch2D_ = 0;
    boxDragActive_ = false;
    moveActive_ = false;
    resetHistory();
    frameAll(true);

    std::set<std::string> missingTextures;
    size_t invalidBrushes = 0;
    for (const Brush& brush : map_.brushes) {
        if (!brush.valid) {
            ++invalidBrushes;
        }
        for (const Face& face : brush.faces) {
            if (textures_.findForFace(face.texture) == nullptr) {
                missingTextures.insert(face.texture);
            }
        }
    }
    for (const Patch& patch : map_.patches) {
        if (textures_.findForFace(patch.texture) == nullptr) {
            missingTextures.insert(patch.texture);
        }
    }

    std::string message = "Opened " + map_.displayName() + "  -  " +
                          std::to_string(map_.brushes.size()) + " brushes";
    if (!map_.patches.empty()) {
        message += ", " + std::to_string(map_.patches.size()) + " patches";
    }
    if (!missingTextures.empty()) {
        message += ", " + std::to_string(missingTextures.size()) +
                   " missing texture name(s)";
    }
    if (invalidBrushes > 0) {
        message += ", " + std::to_string(invalidBrushes) + " invalid brush(es)";
    }
    message += ".";
    setStatus(message, missingTextures.empty() ? ToastKind::Success : ToastKind::Info);

    // Importing a PNG with the same stem as the map texture resolves the
    // missing material automatically.
    return true;
}

bool App::saveDocument() {
    if (map_.filePath.empty()) {
        return saveDocumentAs();
    }
    std::string error;
    if (!saveMapFile(map_, map_.filePath, error)) {
        lastSaveError_ = error;
        showError("Could not save map", error);
        return false;
    }
    map_.modified = false;
    savedMapText_ = saveMapToString(map_);
    savedStateValid_ = true;
    lastSaveError_.clear();
    setStatus("Saved " + map_.displayName() + ".", ToastKind::Success);
    return true;
}

bool App::saveDocumentAs() {
    const auto path = showSaveMapDialog(windowHandle_, map_.filePath);
    if (!path.has_value()) {
        lastSaveError_ = "Save cancelled.";
        return false;
    }
    std::string error;
    if (!saveMapFile(map_, *path, error)) {
        lastSaveError_ = error;
        showError("Could not save map", error);
        return false;
    }
    map_.filePath = *path;
    map_.modified = false;
    savedMapText_ = saveMapToString(map_);
    savedStateValid_ = true;
    lastSaveError_.clear();
    setStatus("Saved " + map_.displayName() + ".", ToastKind::Success);
    return true;
}

void App::importTexturesWithDialog() {
    const auto files = showOpenImageDialog(windowHandle_);
    if (files.empty()) {
        return;
    }
    importTexturePaths(files);
}

void App::importTexturePaths(const std::vector<std::filesystem::path>& files) {
    std::set<std::string> before;
    for (const TextureAsset& texture : textures_.textures()) {
        before.insert(texture.key);
    }

    std::vector<std::string> messages;
    const int imported = textures_.importFiles(files, messages);

    std::string newestTexture;
    for (const TextureAsset& texture : textures_.textures()) {
        if (before.find(texture.key) == before.end()) {
            if (newestTexture.empty() || lowerCopy(texture.name) > lowerCopy(newestTexture)) {
                newestTexture = texture.name;
            }
        }
    }
    if (!newestTexture.empty()) {
        activeTextureName_ = newestTexture;
    }

    if (imported > 0) {
        std::string message = "Imported " + std::to_string(imported) +
                              (imported == 1 ? " texture. " : " textures. ") +
                              "Double-click a texture tile or press Apply to paint faces.";
        if (!messages.empty()) {
            message += " " + std::to_string(messages.size()) + " file(s) skipped.";
        }
        setStatus(message, ToastKind::Success);
    } else if (!messages.empty()) {
        showError("Texture import", joinMessages(messages));
    }
}

void App::processDroppedFiles() {
    if (pendingDroppedFiles_.empty()) {
        return;
    }
    std::vector<std::filesystem::path> files = std::move(pendingDroppedFiles_);
    pendingDroppedFiles_.clear();

    std::vector<std::filesystem::path> images;
    int ignored = 0;
    for (const std::filesystem::path& path : files) {
        if (TextureLibrary::isSupportedImage(path)) {
            images.push_back(path);
        } else {
            ++ignored;
        }
    }
    if (!images.empty()) {
        importTexturePaths(images);
        if (ignored > 0) {
            setStatus(statusText_ + " " + std::to_string(ignored) + " non-image file(s) ignored.");
        }
    } else {
        setStatus("Drop PNG, JPG, TGA, BMP, GIF, PSD or HDR image files to import textures.",
                  ToastKind::Error);
    }
}

namespace {

constexpr ImU32 kStatusInfoU32 = IM_COL32(255, 154, 59, 255);
constexpr ImU32 kStatusErrorU32 = IM_COL32(255, 107, 92, 255);
constexpr ImU32 kStatusSuccessU32 = IM_COL32(125, 209, 139, 255);

bool pointInRect(const ViewportRect& rect, const ImVec2& point) {
    return point.x >= rect.x && point.y >= rect.y && point.x < rect.x + rect.width &&
           point.y < rect.y + rect.height;
}

std::string faceSummary(const Face& face) {
    return faceNormalLabel(face) + "  /  " + displayTextureName(face.texture);
}

std::string compactNumber(float value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.0f", static_cast<double>(value));
    return buffer;
}

float gridStepForZoom(float zoom, float snap) {
    float step = std::max(snap, 1.0f);
    int guard = 0;
    while (step * zoom < 7.0f && guard++ < 32) {
        step *= 2.0f;
    }
    guard = 0;
    while (step * zoom > 34.0f && step > 1.0f && guard++ < 32) {
        step *= 0.5f;
    }
    return step;
}

void drawFootprint(ImDrawList* drawList, const std::vector<ImVec2>& points, ImU32 fill,
                   ImU32 border, float thickness) {
    if (points.size() < 3) {
        return;
    }
    drawList->AddConvexPolyFilled(points.data(), static_cast<int>(points.size()), fill);
    drawList->AddPolyline(points.data(), static_cast<int>(points.size()), border,
                          ImDrawFlags_Closed, thickness);
}

void drawPaneBorder(ImDrawList* drawList, const ViewportRect& rect, bool hovered) {
    drawList->AddRect(ImVec2(rect.x, rect.y),
                      ImVec2(rect.x + rect.width, rect.y + rect.height),
                      hovered ? IM_COL32(94, 106, 122, 255) : theme::borderU32, 0.0f, 0, 1.0f);
}

float distanceToSegmentSquared(const ImVec2& point, const ImVec2& a, const ImVec2& b) {
    const ImVec2 ab(b.x - a.x, b.y - a.y);
    const float lengthSquared2 = ab.x * ab.x + ab.y * ab.y;
    if (lengthSquared2 < 1e-5f) {
        const float dx = point.x - a.x;
        const float dy = point.y - a.y;
        return dx * dx + dy * dy;
    }
    float t = ((point.x - a.x) * ab.x + (point.y - a.y) * ab.y) / lengthSquared2;
    t = clampf(t, 0.0f, 1.0f);
    const float dx = point.x - (a.x + ab.x * t);
    const float dy = point.y - (a.y + ab.y * t);
    return dx * dx + dy * dy;
}

bool rayPlanePoint(const Ray& ray, const Vec3& planePoint, const Vec3& planeNormal, Vec3& out) {
    const float denominator = dot(ray.direction, planeNormal);
    if (std::fabs(denominator) < 1e-5f) {
        return false;
    }
    const float t = dot(planePoint - ray.origin, planeNormal) / denominator;
    if (t < 0.0f) {
        return false;
    }
    out = ray.origin + ray.direction * t;
    return true;
}

bool closestLineParameter(const Ray& ray, const Vec3& lineOrigin, const Vec3& lineDirection,
                          float& outParameter) {
    const Vec3 w0 = lineOrigin - ray.origin;
    const float b = dot(lineDirection, ray.direction);
    const float denominator = 1.0f - b * b;
    if (std::fabs(denominator) < 0.02f) {
        return false;
    }
    const float d = dot(lineDirection, w0);
    const float e = dot(ray.direction, w0);
    outParameter = (b * e - d) / denominator;
    return true;
}

float shortestAngleDelta(float current, float previous) {
    float delta = current - previous;
    while (delta > kPi) {
        delta -= 2.0f * kPi;
    }
    while (delta < -kPi) {
        delta += 2.0f * kPi;
    }
    return delta;
}

ImU32 axisColor(int axis, bool highlighted) {
    if (highlighted) {
        return theme::accentU32;
    }
    switch (axis) {
    case 0:
        return IM_COL32(232, 92, 79, 235);
    case 1:
        return IM_COL32(110, 200, 118, 235);
    case 2:
        return IM_COL32(96, 154, 238, 235);
    default:
        return IM_COL32(220, 228, 238, 235);
    }
}

const char* axisName(int axis) {
    switch (axis) {
    case 0:
        return "X";
    case 1:
        return "Y";
    case 2:
        return "Z";
    default:
        return "XY";
    }
}

Vec3 axisDirection(int axis) {
    switch (axis) {
    case 0:
        return {1.0f, 0.0f, 0.0f};
    case 1:
        return {0.0f, 1.0f, 0.0f};
    default:
        return {0.0f, 0.0f, 1.0f};
    }
}

void axisBasis(int axis, Vec3& u, Vec3& v) {
    switch (axis) {
    case 0:
        u = {0.0f, 1.0f, 0.0f};
        v = {0.0f, 0.0f, 1.0f};
        break;
    case 1:
        u = {1.0f, 0.0f, 0.0f};
        v = {0.0f, 0.0f, 1.0f};
        break;
    default:
        u = {1.0f, 0.0f, 0.0f};
        v = {0.0f, 1.0f, 0.0f};
        break;
    }
}

} // namespace

void App::drawViewport(float x, float y, float width, float height) {
    if (width < 4.0f || height < 4.0f) {
        return;
    }

    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("##viewport", nullptr, kViewportFlags);

    ImGuiIO& io = ImGui::GetIO();
    const float splitterHeight = S(7.0f);
    const float usable = std::max(1.0f, height - splitterHeight);
    const float minimumPane = std::min(S(110.0f), usable * 0.5f);
    float twoDHeight = usable * clampf(viewportSplit_, 0.15f, 0.85f);
    twoDHeight = clampf(twoDHeight, minimumPane,
                        std::max(minimumPane, usable - minimumPane));

    rect2D_ = {x, y, width, twoDHeight};
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    ImGui::InvisibleButton("##view2d", ImVec2(width, twoDHeight),
                           ImGuiButtonFlags_MouseButtonLeft |
                               ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered2D = ImGui::IsItemHovered();
    interact2D(rect2D_, hovered2D);

    ImGui::SetCursorScreenPos(ImVec2(x, y + twoDHeight));
    ImGui::InvisibleButton("##viewport_splitter", ImVec2(width, splitterHeight),
                           ImGuiButtonFlags_MouseButtonLeft);
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        const float ratio = (io.MousePos.y - y) / std::max(height, 1.0f);
        viewportSplit_ = clampf(ratio, 0.15f, 0.85f);
    }

    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(x, y + twoDHeight), ImVec2(x + width, y + twoDHeight + splitterHeight),
        IM_COL32(20, 24, 30, 255));
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(x, y + twoDHeight + splitterHeight * 0.5f),
        ImVec2(x + width, y + twoDHeight + splitterHeight * 0.5f),
        IM_COL32(56, 65, 78, 255), 1.0f);

    rect3D_ = {x, y + twoDHeight + splitterHeight, width,
               std::max(1.0f, height - twoDHeight - splitterHeight)};
    ImGui::SetCursorScreenPos(ImVec2(rect3D_.x, rect3D_.y));
    ImGui::InvisibleButton("##view3d", ImVec2(rect3D_.width, rect3D_.height),
                           ImGuiButtonFlags_MouseButtonLeft |
                               ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered3D = ImGui::IsItemHovered();
    interact3D(rect3D_, hovered3D);

    draw2D(rect2D_, hovered2D);
    draw3DOverlay(rect3D_, hovered3D);

    ImGui::End();
    ImGui::PopStyleVar();
}

ImVec2 App::worldTo2D(const Vec2& point, const ViewportRect& rect) const {
    const float zoom = std::max(view2DZoom_, 1e-4f);
    return ImVec2(rect.x + rect.width * 0.5f + (point.x - view2DCenter_.x) * zoom,
                  rect.y + rect.height * 0.5f - (point.y - view2DCenter_.y) * zoom);
}

Vec2 App::screenTo2D(const ImVec2& screen, const ViewportRect& rect) const {
    const float zoom = std::max(view2DZoom_, 1e-4f);
    return Vec2(view2DCenter_.x + (screen.x - (rect.x + rect.width * 0.5f)) / zoom,
                view2DCenter_.y - (screen.y - (rect.y + rect.height * 0.5f)) / zoom);
}

Vec2 App::snapPoint(const Vec2& point) const {
    const float step = std::max(snap_, 0.01f);
    return Vec2(std::round(point.x / step) * step, std::round(point.y / step) * step);
}

void App::interact2D(const ViewportRect& rect, bool hovered) {
    ImGuiIO& io = ImGui::GetIO();
    cursorIn2D_ = hovered;
    cursorWorld2D_ = screenTo2D(io.MousePos, rect);
    const bool contentHovered = hovered && io.MousePos.y > rect.y + S(24.0f);

    if (hovered && io.MouseWheel != 0.0f) {
        const Vec2 before = screenTo2D(io.MousePos, rect);
        view2DZoom_ =
            clampf(view2DZoom_ * std::pow(1.18f, io.MouseWheel), 0.015f, 12.0f);
        const Vec2 after = screenTo2D(io.MousePos, rect);
        view2DCenter_ += before - after;
    }

    const bool altLeftDown = io.KeyAlt && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) ||
                    ImGui::IsMouseClicked(ImGuiMouseButton_Right) ||
                    (io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))) {
        panning2D_ = true;
    }
    if (panning2D_) {
        const bool anyDown = ImGui::IsMouseDown(ImGuiMouseButton_Middle) ||
                             ImGui::IsMouseDown(ImGuiMouseButton_Right) || altLeftDown;
        if (anyDown) {
            view2DCenter_.x -= io.MouseDelta.x / std::max(view2DZoom_, 1e-4f);
            view2DCenter_.y += io.MouseDelta.y / std::max(view2DZoom_, 1e-4f);
        } else {
            panning2D_ = false;
        }
    }

    if (moveActive_) {
        bool targetExists = false;
        if (moveEntity_) {
            targetExists = map_.entityById(moveEntityId_) != nullptr;
        } else if (movePatch_) {
            targetExists = map_.patchById(movePatchOriginal_.id) != nullptr;
        } else {
            targetExists = map_.brushById(moveOriginal_.id) != nullptr;
        }
        if (!targetExists) {
            moveActive_ = false;
            movePatch_ = false;
            moveEntity_ = false;
            moveEntityId_ = 0;
        }
    }

    if (contentHovered && !panning2D_ && !io.KeyAlt &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (tool_ == Tool::Box) {
            boxDragActive_ = true;
            boxDragStart_ = snapPoint(cursorWorld2D_);
            boxDragCurrent_ = boxDragStart_;
        } else if (tool_ == Tool::Rotate) {
            const int patchHit = pickPatch2D(cursorWorld2D_);
            const int brushHit = patchHit == 0 ? pickBrush2D(cursorWorld2D_) : 0;
            if (patchHit != 0) {
                if (patchHit != selectedPatchId_) {
                    selectPatch(patchHit);
                }
                if (Patch* patch = map_.patchById(patchHit)) {
                    rotate2DActive_ = true;
                    rotate2DPatch_ = true;
                    rotate2DOriginalPatch_ = *patch;
                    rotate2DCenter_ = patch->bounds.valid()
                                          ? patch->bounds.center()
                                          : Vec3{cursorWorld2D_.x, cursorWorld2D_.y, 0.0f};
                    const float dx = cursorWorld2D_.x - rotate2DCenter_.x;
                    const float dy = cursorWorld2D_.y - rotate2DCenter_.y;
                    rotate2DLastAngle_ = std::atan2(dy, dx);
                    rotate2DRawAngle_ = 0.0f;
                    rotate2DAngle_ = 0.0f;
                    rotate2DHistoryPushed_ = false;
                }
            } else if (brushHit != 0) {
                if (brushHit != selectedBrushId_) {
                    selectBrush(brushHit, -1);
                }
                if (Brush* brush = map_.brushById(brushHit)) {
                    rotate2DActive_ = true;
                    rotate2DPatch_ = false;
                    rotate2DOriginal_ = *brush;
                    rotate2DCenter_ = brush->bounds.valid()
                                          ? brush->bounds.center()
                                          : Vec3{cursorWorld2D_.x, cursorWorld2D_.y, 0.0f};
                    const float dx = cursorWorld2D_.x - rotate2DCenter_.x;
                    const float dy = cursorWorld2D_.y - rotate2DCenter_.y;
                    rotate2DLastAngle_ = std::atan2(dy, dx);
                    rotate2DRawAngle_ = 0.0f;
                    rotate2DAngle_ = 0.0f;
                    rotate2DHistoryPushed_ = false;
                }
            } else {
                clearSelection();
            }
        } else {
            const int entityHit = pickEntity2D(cursorWorld2D_);
            if (entityHit != 0) {
                if (entityHit != selectedEntityId_) {
                    selectEntity(entityHit);
                }
                if (const Entity* entity = map_.entityById(entityHit)) {
                    setStatus("Selected entity #" + std::to_string(entity->id) + " (" +
                                  entity->classname() + ").");
                    moveActive_ = true;
                    moveEntity_ = true;
                    moveEntityId_ = entity->id;
                    movePatch_ = false;
                    moveEntityOriginal_ = map_;
                    moveStartSnapped_ = snapPoint(cursorWorld2D_);
                    moveDelta_ = Vec2(0.0f, 0.0f);
                    moveHistoryPushed_ = false;
                }
            } else {
                const int patchHit = pickPatch2D(cursorWorld2D_);
                const int brushHit = patchHit == 0 ? pickBrush2D(cursorWorld2D_) : 0;
                if (patchHit != 0) {
                    if (patchHit != selectedPatchId_) {
                        selectPatch(patchHit);
                    }
                    if (Patch* patch = map_.patchById(patchHit)) {
                        moveActive_ = true;
                        movePatch_ = true;
                        movePatchOriginal_ = *patch;
                        moveStartSnapped_ = snapPoint(cursorWorld2D_);
                        moveDelta_ = Vec2(0.0f, 0.0f);
                        moveHistoryPushed_ = false;
                    }
                } else if (brushHit != 0) {
                    if (brushHit != selectedBrushId_) {
                        selectBrush(brushHit, -1);
                    }
                    if (Brush* brush = map_.brushById(brushHit)) {
                        moveActive_ = true;
                        movePatch_ = false;
                        moveOriginal_ = *brush;
                        moveStartSnapped_ = snapPoint(cursorWorld2D_);
                        moveDelta_ = Vec2(0.0f, 0.0f);
                        moveHistoryPushed_ = false;
                    }
                } else {
                    clearSelection();
                }
            }
        }
    }

    if (boxDragActive_) {
        boxDragCurrent_ = snapPoint(cursorWorld2D_);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            boxDragActive_ = false;
            const Vec2 minimum(std::min(boxDragStart_.x, boxDragCurrent_.x),
                               std::min(boxDragStart_.y, boxDragCurrent_.y));
            const Vec2 maximum(std::max(boxDragStart_.x, boxDragCurrent_.x),
                               std::max(boxDragStart_.y, boxDragCurrent_.y));
            if (maximum.x - minimum.x >= 1.0f && maximum.y - minimum.y >= 1.0f) {
                createBox(Vec3{minimum.x, minimum.y, brushBaseZ_},
                          Vec3{maximum.x, maximum.y, brushBaseZ_ + brushHeight_});
            }
        }
    }

    if (moveActive_) {
        const Vec2 target = snapPoint(cursorWorld2D_);
        const Vec2 delta(target.x - moveStartSnapped_.x, target.y - moveStartSnapped_.y);
        if (std::fabs(delta.x - moveDelta_.x) > 0.001f ||
            std::fabs(delta.y - moveDelta_.y) > 0.001f) {
            if (!moveHistoryPushed_) {
                beginEdit(moveEntity_ ? "Move entity"
                                      : (movePatch_ ? "Move patch" : "Move brush"));
                moveHistoryPushed_ = true;
            }
            moveDelta_ = delta;
            if (moveEntity_) {
                map_ = moveEntityOriginal_;
                translateEntity(map_, moveEntityId_, Vec3{delta.x, delta.y, 0.0f});
            } else if (movePatch_) {
                if (Patch* patch = map_.patchById(movePatchOriginal_.id)) {
                    *patch = movePatchOriginal_;
                    translatePatch(*patch, Vec3{delta.x, delta.y, 0.0f});
                }
            } else if (Brush* brush = map_.brushById(moveOriginal_.id)) {
                *brush = moveOriginal_;
                translateBrush(*brush, Vec3{delta.x, delta.y, 0.0f});
            }
            map_.modified = true;
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const bool moved =
                std::fabs(moveDelta_.x) > 0.001f || std::fabs(moveDelta_.y) > 0.001f;
            if (!moved && moveHistoryPushed_) {
                discardPendingEdit();
                refreshModifiedFlag();
            }
            moveActive_ = false;
            moveHistoryPushed_ = false;
            if (moved) {
                const int movedId = moveEntity_
                                        ? moveEntityId_
                                        : (movePatch_ ? movePatchOriginal_.id
                                                      : moveOriginal_.id);
                const char* movedKind = moveEntity_
                                            ? "entity"
                                            : (movePatch_ ? "patch" : "brush");
                setStatus(std::string("Moved ") + movedKind + " #" +
                              std::to_string(movedId) + " by " +
                              compactNumber(moveDelta_.x) + ", " +
                              compactNumber(moveDelta_.y) + " units.",
                          ToastKind::Success);
            }
            movePatch_ = false;
            moveEntity_ = false;
            moveEntityId_ = 0;
            moveDelta_ = Vec2(0.0f, 0.0f);
        }
    }

    if (rotate2DActive_) {
        const float dx = cursorWorld2D_.x - rotate2DCenter_.x;
        const float dy = cursorWorld2D_.y - rotate2DCenter_.y;
        const float current = std::atan2(dy, dx);
        const float delta = shortestAngleDelta(current, rotate2DLastAngle_);
        rotate2DLastAngle_ = current;
        rotate2DRawAngle_ += degrees(delta);

        const float step = io.KeyShift ? 1.0f : 15.0f;
        const float snapped = std::round(rotate2DRawAngle_ / step) * step;
        if (std::fabs(snapped - rotate2DAngle_) > 0.001f) {
            rotate2DAngle_ = snapped;
            if (rotate2DPatch_) {
                if (Patch* patch = map_.patchById(rotate2DOriginalPatch_.id)) {
                    if (std::fabs(snapped) < 0.001f) {
                        *patch = rotate2DOriginalPatch_;
                    } else {
                        if (!rotate2DHistoryPushed_) {
                            beginEdit("Rotate patch");
                            rotate2DHistoryPushed_ = true;
                        }
                        *patch = rotate2DOriginalPatch_;
                        rotatePatch(*patch, rotate2DCenter_, Vec3{0.0f, 0.0f, 1.0f}, snapped);
                        map_.modified = true;
                        setStatus("Rotate Z: " + compactNumber(snapped) + " deg",
                                  ToastKind::Success);
                    }
                }
            } else if (Brush* brush = map_.brushById(rotate2DOriginal_.id)) {
                if (std::fabs(snapped) < 0.001f) {
                    *brush = rotate2DOriginal_;
                } else {
                    if (!rotate2DHistoryPushed_) {
                        beginEdit("Rotate brush");
                        rotate2DHistoryPushed_ = true;
                    }
                    *brush = rotate2DOriginal_;
                    rotateBrush(*brush, rotate2DCenter_, Vec3{0.0f, 0.0f, 1.0f}, snapped);
                    map_.modified = true;
                    setStatus("Rotate Z: " + compactNumber(snapped) + " deg",
                              ToastKind::Success);
                }
            }
        }

        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const bool rotated = std::fabs(rotate2DAngle_) > 0.001f;
            if (!rotated && rotate2DHistoryPushed_) {
                discardPendingEdit();
                refreshModifiedFlag();
            }
            rotate2DActive_ = false;
            rotate2DHistoryPushed_ = false;
            if (rotated) {
                const int rotatedId = rotate2DPatch_ ? rotate2DOriginalPatch_.id
                                                     : rotate2DOriginal_.id;
                setStatus(std::string(rotate2DPatch_ ? "Rotated patch #" : "Rotated brush #") +
                              std::to_string(rotatedId) + " by " +
                              compactNumber(rotate2DAngle_) + " deg around Z.",
                          ToastKind::Success);
            }
            rotate2DPatch_ = false;
            rotate2DAngle_ = 0.0f;
            rotate2DRawAngle_ = 0.0f;
        }
    }

    hoveredBrush2D_ = 0;
    hoveredEntity2D_ = 0;
    hoveredPatch2D_ = 0;
    if (contentHovered && !panning2D_ && !boxDragActive_ && !moveActive_ &&
        !rotate2DActive_) {
        hoveredEntity2D_ = pickEntity2D(cursorWorld2D_);
        if (hoveredEntity2D_ == 0) {
            hoveredPatch2D_ = pickPatch2D(cursorWorld2D_);
            if (hoveredPatch2D_ == 0) {
                hoveredBrush2D_ = pickBrush2D(cursorWorld2D_);
            }
        }
    }

    if (panning2D_) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    } else if (moveActive_ || rotate2DActive_ || hoveredEntity2D_ != 0 ||
               hoveredPatch2D_ != 0 || hoveredBrush2D_ != 0 ||
               (contentHovered && (tool_ == Tool::Box || tool_ == Tool::Rotate))) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
}

void App::draw2D(const ViewportRect& rect, bool hovered) {
    if (rect.width < 2.0f || rect.height < 2.0f) {
        return;
    }
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 paneMin(rect.x, rect.y);
    const ImVec2 paneMax(rect.x + rect.width, rect.y + rect.height);
    drawList->AddRectFilledMultiColor(paneMin, paneMax, IM_COL32(27, 33, 41, 255),
                                      IM_COL32(24, 29, 37, 255), IM_COL32(15, 18, 24, 255),
                                      IM_COL32(17, 21, 27, 255));

    drawList->PushClipRect(paneMin, paneMax, true);

    const float zoom = std::max(view2DZoom_, 1e-4f);
    const float step = gridStepForZoom(zoom, snap_);
    const Vec2 topLeft = screenTo2D(ImVec2(rect.x, rect.y), rect);
    const Vec2 bottomRight = screenTo2D(ImVec2(rect.x + rect.width, rect.y + rect.height), rect);
    const float minWorldX = std::min(topLeft.x, bottomRight.x);
    const float maxWorldX = std::max(topLeft.x, bottomRight.x);
    const float minWorldY = std::min(topLeft.y, bottomRight.y);
    const float maxWorldY = std::max(topLeft.y, bottomRight.y);

    const long startX = static_cast<long>(std::floor(minWorldX / step));
    const long endX = static_cast<long>(std::ceil(maxWorldX / step));
    if (endX - startX < 4096) {
        for (long i = startX; i <= endX; ++i) {
            const float x = static_cast<float>(i) * step;
            const float sx = worldTo2D(Vec2(x, 0.0f), rect).x;
            const bool major = (i % 8) == 0;
            drawList->AddLine(ImVec2(sx, paneMin.y), ImVec2(sx, paneMax.y),
                              major ? IM_COL32(111, 125, 143, 58)
                                    : IM_COL32(97, 110, 126, 24),
                              1.0f);
        }
    }
    const long startY = static_cast<long>(std::floor(minWorldY / step));
    const long endY = static_cast<long>(std::ceil(maxWorldY / step));
    if (endY - startY < 4096) {
        for (long i = startY; i <= endY; ++i) {
            const float y = static_cast<float>(i) * step;
            const float sy = worldTo2D(Vec2(0.0f, y), rect).y;
            const bool major = (i % 8) == 0;
            drawList->AddLine(ImVec2(paneMin.x, sy), ImVec2(paneMax.x, sy),
                              major ? IM_COL32(111, 125, 143, 58)
                                    : IM_COL32(97, 110, 126, 24),
                              1.0f);
        }
    }

    const ImVec2 origin = worldTo2D(Vec2(0.0f, 0.0f), rect);
    if (origin.x >= paneMin.x && origin.x <= paneMax.x) {
        drawList->AddLine(ImVec2(origin.x, paneMin.y), ImVec2(origin.x, paneMax.y),
                          IM_COL32(214, 94, 78, 110), 1.0f);
    }
    if (origin.y >= paneMin.y && origin.y <= paneMax.y) {
        drawList->AddLine(ImVec2(paneMin.x, origin.y), ImVec2(paneMax.x, origin.y),
                          IM_COL32(100, 184, 112, 105), 1.0f);
    }

    for (const Brush& brush : map_.brushes) {
        std::vector<Vec2> hull = brushFootprintHull(brush);
        if (hull.size() < 3) {
            continue;
        }
        std::vector<ImVec2> points;
        points.reserve(hull.size());
        for (const Vec2& point : hull) {
            points.push_back(worldTo2D(point, rect));
        }
        const bool selected = brush.id == selectedBrushId_;
        const bool hoveredBrush = brush.id == hoveredBrush2D_;
        const ImU32 fill = selected ? IM_COL32(255, 154, 59, 42)
                                    : (hoveredBrush ? IM_COL32(255, 190, 120, 28)
                                                    : IM_COL32(133, 152, 176, 15));
        const ImU32 border = selected
                                 ? IM_COL32(255, 168, 78, 235)
                                 : (hoveredBrush ? IM_COL32(244, 192, 134, 205)
                                                 : IM_COL32(122, 140, 163, 150));
        drawFootprint(drawList, points, fill, border, selected ? 1.8f : 1.0f);

        if (selected) {
            Vec2 centroid(0.0f, 0.0f);
            for (const Vec2& point : hull) {
                centroid += point;
            }
            centroid = centroid * (1.0f / static_cast<float>(hull.size()));
            const ImVec2 labelPosition = worldTo2D(centroid, rect);
            const std::string label = "#" + std::to_string(brush.id);
            const ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
            const ImVec2 boxMin(labelPosition.x - textSize.x * 0.5f - S(4.0f),
                                labelPosition.y - textSize.y * 0.5f - S(2.0f));
            const ImVec2 boxMax(labelPosition.x + textSize.x * 0.5f + S(4.0f),
                                labelPosition.y + textSize.y * 0.5f + S(2.0f));
            drawList->AddRectFilled(boxMin, boxMax, IM_COL32(15, 18, 23, 190), S(2.0f));
            drawList->AddText(ImVec2(boxMin.x + S(4.0f), boxMin.y + S(2.0f)),
                              theme::accentU32, label.c_str());
        }
    }

    for (const Patch& patch : map_.patches) {
        if (!patch.valid || patch.vertices.size() < 3 ||
            patch.triangleIndices.size() < 3) {
            continue;
        }
        const bool selected = patch.id == selectedPatchId_;
        const bool hoveredPatch = patch.id == hoveredPatch2D_;
        const ImU32 fill = selected ? IM_COL32(255, 154, 59, 44)
                                    : (hoveredPatch ? IM_COL32(255, 190, 120, 30)
                                                    : IM_COL32(104, 196, 150, 20));
        const ImU32 border = selected
                                 ? IM_COL32(255, 168, 78, 235)
                                 : (hoveredPatch ? IM_COL32(244, 192, 134, 205)
                                                 : IM_COL32(112, 176, 150, 150));
        for (size_t i = 0; i + 2 < patch.triangleIndices.size(); i += 3) {
            const int ia = patch.triangleIndices[i];
            const int ib = patch.triangleIndices[i + 1];
            const int ic = patch.triangleIndices[i + 2];
            if (ia < 0 || ib < 0 || ic < 0 ||
                ia >= static_cast<int>(patch.vertices.size()) ||
                ib >= static_cast<int>(patch.vertices.size()) ||
                ic >= static_cast<int>(patch.vertices.size())) {
                continue;
            }
            const Vec3& a = patch.vertices[static_cast<size_t>(ia)];
            const Vec3& b = patch.vertices[static_cast<size_t>(ib)];
            const Vec3& c = patch.vertices[static_cast<size_t>(ic)];
            drawList->AddTriangleFilled(worldTo2D(Vec2{a.x, a.y}, rect),
                                        worldTo2D(Vec2{b.x, b.y}, rect),
                                        worldTo2D(Vec2{c.x, c.y}, rect), fill);
        }
        if (patch.tessCols >= 2 && patch.tessRows >= 2) {
            for (int row = 0; row < patch.tessRows; ++row) {
                for (int col = 0; col + 1 < patch.tessCols; ++col) {
                    const Vec3& a =
                        patch.vertices[static_cast<size_t>(row * patch.tessCols + col)];
                    const Vec3& b =
                        patch.vertices[static_cast<size_t>(row * patch.tessCols + col + 1)];
                    drawList->AddLine(worldTo2D(Vec2{a.x, a.y}, rect),
                                      worldTo2D(Vec2{b.x, b.y}, rect), border, 1.0f);
                }
            }
            for (int col = 0; col < patch.tessCols; ++col) {
                for (int row = 0; row + 1 < patch.tessRows; ++row) {
                    const Vec3& a =
                        patch.vertices[static_cast<size_t>(row * patch.tessCols + col)];
                    const Vec3& b =
                        patch.vertices[static_cast<size_t>((row + 1) * patch.tessCols + col)];
                    drawList->AddLine(worldTo2D(Vec2{a.x, a.y}, rect),
                                      worldTo2D(Vec2{b.x, b.y}, rect), border, 1.0f);
                }
            }
        }
        if (selected && patch.bounds.valid()) {
            const Vec3 center = patch.bounds.center();
            const ImVec2 labelPosition = worldTo2D(Vec2{center.x, center.y}, rect);
            const std::string label = "Patch #" + std::to_string(patch.id);
            const ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
            const ImVec2 boxMin(labelPosition.x - textSize.x * 0.5f - S(4.0f),
                                labelPosition.y - textSize.y * 0.5f - S(2.0f));
            const ImVec2 boxMax(labelPosition.x + textSize.x * 0.5f + S(4.0f),
                                labelPosition.y + textSize.y * 0.5f + S(2.0f));
            drawList->AddRectFilled(boxMin, boxMax, IM_COL32(15, 18, 23, 190), S(2.0f));
            drawList->AddText(ImVec2(boxMin.x + S(4.0f), boxMin.y + S(2.0f)),
                              theme::accentU32, label.c_str());
        }
    }

    if (const Brush* brush = map_.brushById(selectedBrushId_)) {
        if (selectedFace_ >= 0 && selectedFace_ < static_cast<int>(brush->faces.size())) {
            const Face& face = brush->faces[selectedFace_];
            if (face.displacement.enabled && !face.displacement.triangleIndices.empty() &&
                face.displacement.gridPoints.size() >= 3) {
                const auto& points = face.displacement.gridPoints;
                const auto& indices = face.displacement.triangleIndices;
                for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                    const int ia = indices[i];
                    const int ib = indices[i + 1];
                    const int ic = indices[i + 2];
                    if (ia < 0 || ib < 0 || ic < 0 ||
                        ia >= static_cast<int>(points.size()) ||
                        ib >= static_cast<int>(points.size()) ||
                        ic >= static_cast<int>(points.size())) {
                        continue;
                    }
                    const Vec3& a = points[static_cast<size_t>(ia)];
                    const Vec3& b = points[static_cast<size_t>(ib)];
                    const Vec3& c = points[static_cast<size_t>(ic)];
                    drawList->AddTriangleFilled(worldTo2D(Vec2{a.x, a.y}, rect),
                                                worldTo2D(Vec2{b.x, b.y}, rect),
                                                worldTo2D(Vec2{c.x, c.y}, rect),
                                                IM_COL32(255, 154, 59, 46));
                }
            } else if (face.polygon.size() >= 3) {
                std::vector<ImVec2> points;
                points.reserve(face.polygon.size());
                for (const Vec3& vertex : face.polygon) {
                    points.push_back(worldTo2D(Vec2(vertex.x, vertex.y), rect));
                }
                const std::vector<int> indices = triangulatePolygon(face.polygon, face.normal);
                for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                    const int ia = indices[i];
                    const int ib = indices[i + 1];
                    const int ic = indices[i + 2];
                    if (ia < 0 || ib < 0 || ic < 0 ||
                        ia >= static_cast<int>(points.size()) ||
                        ib >= static_cast<int>(points.size()) ||
                        ic >= static_cast<int>(points.size())) {
                        continue;
                    }
                    drawList->AddTriangleFilled(points[static_cast<size_t>(ia)],
                                                points[static_cast<size_t>(ib)],
                                                points[static_cast<size_t>(ic)],
                                                IM_COL32(255, 154, 59, 46));
                }
                drawList->AddPolyline(points.data(), static_cast<int>(points.size()),
                                      IM_COL32(255, 178, 92, 225), ImDrawFlags_Closed, 1.5f);
            }
        }
    }

    const Entity* world = map_.worldEntity();
    for (const Entity& entity : map_.entities) {
        if (world != nullptr && entity.id == world->id) {
            continue;
        }
        Vec3 origin;
        if (!entityOriginForDisplay(entity, origin)) {
            continue;
        }
        const ImVec2 position = worldTo2D(Vec2{origin.x, origin.y}, rect);
        if (position.x < paneMin.x - S(14.0f) || position.x > paneMax.x + S(14.0f) ||
            position.y < paneMin.y - S(14.0f) || position.y > paneMax.y + S(14.0f) ||
            position.y < paneMin.y + S(24.0f)) {
            continue;
        }
        const bool selected = entity.id == selectedEntityId_;
        const bool hoveredEntity = entity.id == hoveredEntity2D_;
        const float radius = selected ? S(7.0f) : (hoveredEntity ? S(5.8f) : S(4.5f));
        const ImVec2 diamond[4] = {
            ImVec2(position.x, position.y - radius),
            ImVec2(position.x + radius, position.y),
            ImVec2(position.x, position.y + radius),
            ImVec2(position.x - radius, position.y),
        };
        const ImU32 fill = selected ? IM_COL32(255, 154, 59, 84)
                                    : (hoveredEntity ? IM_COL32(120, 200, 255, 70)
                                                     : IM_COL32(92, 170, 230, 40));
        const ImU32 border = selected ? IM_COL32(255, 178, 92, 245)
                                      : (hoveredEntity ? IM_COL32(176, 228, 255, 238)
                                                       : IM_COL32(100, 185, 245, 188));
        drawList->AddConvexPolyFilled(diamond, 4, fill);
        drawList->AddPolyline(diamond, 4, border, ImDrawFlags_Closed,
                              selected ? 1.8f : 1.2f);
        drawList->AddCircleFilled(position, S(1.5f), border, 8);
        if (selected || hoveredEntity) {
            const std::string className = entity.classname();
            const std::string label = "#" + std::to_string(entity.id) +
                                      (className.empty() ? std::string() : " " + className);
            const ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
            ImVec2 boxMin(position.x + S(10.0f), position.y - textSize.y - S(5.0f));
            boxMin.x = std::min(boxMin.x, paneMax.x - textSize.x - S(12.0f));
            boxMin.y = std::max(boxMin.y, paneMin.y + S(28.0f));
            drawList->AddRectFilled(
                boxMin,
                ImVec2(boxMin.x + textSize.x + S(8.0f), boxMin.y + textSize.y + S(4.0f)),
                IM_COL32(15, 18, 23, 205), S(2.0f));
            drawList->AddText(ImVec2(boxMin.x + S(4.0f), boxMin.y + S(2.0f)),
                              selected ? theme::accentU32 : IM_COL32(176, 228, 255, 255),
                              label.c_str());
        }
    }

    if (boxDragActive_) {
        const ImVec2 start = worldTo2D(boxDragStart_, rect);
        const ImVec2 current = worldTo2D(boxDragCurrent_, rect);
        const ImVec2 boxMin(std::min(start.x, current.x), std::min(start.y, current.y));
        const ImVec2 boxMax(std::max(start.x, current.x), std::max(start.y, current.y));
        drawList->AddRectFilled(boxMin, boxMax, IM_COL32(255, 154, 59, 34));
        drawList->AddRect(boxMin, boxMax, theme::accentU32, 0.0f, 0, 1.5f);
        const std::string label =
            compactNumber(std::fabs(boxDragCurrent_.x - boxDragStart_.x)) + " x " +
            compactNumber(std::fabs(boxDragCurrent_.y - boxDragStart_.y));
        drawList->AddText(ImVec2(boxMax.x + S(6.0f), boxMax.y + S(4.0f)),
                          theme::accentU32, label.c_str());
    }

    if (rotate2DActive_) {
        const ImVec2 center =
            worldTo2D(Vec2(rotate2DCenter_.x, rotate2DCenter_.y), rect);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        drawList->AddCircle(center, S(9.0f), theme::accentU32, 24, 1.6f);
        drawList->AddLine(ImVec2(center.x - S(12.0f), center.y),
                          ImVec2(center.x + S(12.0f), center.y),
                          IM_COL32(255, 178, 92, 170), 1.0f);
        drawList->AddLine(ImVec2(center.x, center.y - S(12.0f)),
                          ImVec2(center.x, center.y + S(12.0f)),
                          IM_COL32(255, 178, 92, 170), 1.0f);
        drawList->AddLine(center, mouse, IM_COL32(255, 178, 92, 210), 1.2f);
        const std::string label = compactNumber(rotate2DAngle_) + " deg";
        drawList->AddRectFilled(
            ImVec2(mouse.x + S(10.0f), mouse.y + S(9.0f)),
            ImVec2(mouse.x + S(18.0f) + ImGui::CalcTextSize(label.c_str()).x,
                   mouse.y + S(13.0f) + ImGui::GetTextLineHeight()),
            IM_COL32(13, 16, 20, 200), S(2.0f));
        drawList->AddText(ImVec2(mouse.x + S(14.0f), mouse.y + S(11.0f)),
                          theme::accentU32, label.c_str());
    } else if (tool_ == Tool::Rotate) {
        if (selectedBrushId_ != 0 || selectedPatchId_ != 0) {
            Vec3 center3;
            if (selectedTransformCenter(center3)) {
                const ImVec2 center = worldTo2D(Vec2(center3.x, center3.y), rect);
                drawList->AddCircle(center, S(7.0f), IM_COL32(255, 178, 92, 170), 20,
                                    1.2f);
                drawList->AddLine(ImVec2(center.x - S(4.0f), center.y),
                                  ImVec2(center.x + S(4.0f), center.y),
                                  IM_COL32(255, 178, 92, 170), 1.0f);
                drawList->AddLine(ImVec2(center.x, center.y - S(4.0f)),
                                  ImVec2(center.x, center.y + S(4.0f)),
                                  IM_COL32(255, 178, 92, 170), 1.0f);
            }
        }
    }

    if (hovered && !boxDragActive_ && !moveActive_ && !rotate2DActive_ &&
        !panning2D_) {
        const Vec2 snapped = snapPoint(cursorWorld2D_);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        drawList->AddLine(ImVec2(mouse.x - S(7.0f), mouse.y),
                          ImVec2(mouse.x - S(2.0f), mouse.y), IM_COL32(205, 214, 226, 150));
        drawList->AddLine(ImVec2(mouse.x + S(2.0f), mouse.y),
                          ImVec2(mouse.x + S(7.0f), mouse.y), IM_COL32(205, 214, 226, 150));
        drawList->AddLine(ImVec2(mouse.x, mouse.y - S(7.0f)),
                          ImVec2(mouse.x, mouse.y - S(2.0f)), IM_COL32(205, 214, 226, 150));
        drawList->AddLine(ImVec2(mouse.x, mouse.y + S(2.0f)),
                          ImVec2(mouse.x, mouse.y + S(7.0f)), IM_COL32(205, 214, 226, 150));

        const std::string coordinates = "X " + compactNumber(snapped.x) + "   Y " +
                                        compactNumber(snapped.y);
        const ImVec2 textSize = ImGui::CalcTextSize(coordinates.c_str());
        ImVec2 textPosition(mouse.x + S(12.0f), mouse.y + S(10.0f));
        textPosition.x = std::min(textPosition.x, paneMax.x - textSize.x - S(8.0f));
        textPosition.y = std::min(textPosition.y, paneMax.y - textSize.y - S(8.0f));
        drawList->AddRectFilled(
            ImVec2(textPosition.x - S(4.0f), textPosition.y - S(2.0f)),
            ImVec2(textPosition.x + textSize.x + S(4.0f),
                   textPosition.y + textSize.y + S(2.0f)),
            IM_COL32(13, 16, 20, 185), S(2.0f));
        drawList->AddText(textPosition, theme::textMutedU32, coordinates.c_str());
    }

    drawList->PopClipRect();

    const std::string info = "Snap " + compactNumber(snap_) + "   Grid " +
                             compactNumber(step);
    drawPaneBorder(drawList, rect, hovered);
    drawPaneHeader(drawList, paneMin, ImVec2(paneMax.x, paneMin.y + S(24.0f)),
                   "TOP VIEW", info.c_str(), true);
}

int App::pickBrush2D(const Vec2& worldPoint) const {
    for (auto it = map_.brushes.rbegin(); it != map_.brushes.rend(); ++it) {
        if (isPointInsideBrushFootprint(*it, worldPoint)) {
            return it->id;
        }
    }
    return 0;
}

int App::pickPatch2D(const Vec2& worldPoint) const {
    const float screenTolerance = S(4.0f) / std::max(view2DZoom_, 1e-4f);
    for (auto it = map_.patches.rbegin(); it != map_.patches.rend(); ++it) {
        const Patch& patch = *it;
        if (!patch.valid || patch.vertices.size() < 3 ||
            patch.triangleIndices.size() < 3) {
            continue;
        }
        Vec2 minimum{std::numeric_limits<float>::max(),
                     std::numeric_limits<float>::max()};
        Vec2 maximum{std::numeric_limits<float>::lowest(),
                     std::numeric_limits<float>::lowest()};
        for (const Vec3& vertex : patch.vertices) {
            minimum.x = std::min(minimum.x, vertex.x);
            minimum.y = std::min(minimum.y, vertex.y);
            maximum.x = std::max(maximum.x, vertex.x);
            maximum.y = std::max(maximum.y, vertex.y);
        }
        for (size_t i = 0; i + 2 < patch.triangleIndices.size(); i += 3) {
            const int ia = patch.triangleIndices[i];
            const int ib = patch.triangleIndices[i + 1];
            const int ic = patch.triangleIndices[i + 2];
            if (ia < 0 || ib < 0 || ic < 0 ||
                ia >= static_cast<int>(patch.vertices.size()) ||
                ib >= static_cast<int>(patch.vertices.size()) ||
                ic >= static_cast<int>(patch.vertices.size())) {
                continue;
            }
            const Vec3& a = patch.vertices[static_cast<size_t>(ia)];
            const Vec3& b = patch.vertices[static_cast<size_t>(ib)];
            const Vec3& c = patch.vertices[static_cast<size_t>(ic)];
            if (pointInTriangle2D(worldPoint, Vec2{a.x, a.y}, Vec2{b.x, b.y},
                                  Vec2{c.x, c.y})) {
                return patch.id;
            }
        }
        // Edge-on patches collapse to a line in the Top view; fall back to a
        // thin bounds test so they can still be picked.
        const float spanX = maximum.x - minimum.x;
        const float spanY = maximum.y - minimum.y;
        if ((spanX < screenTolerance * 4.0f || spanY < screenTolerance * 4.0f) &&
            worldPoint.x >= minimum.x - screenTolerance &&
            worldPoint.x <= maximum.x + screenTolerance &&
            worldPoint.y >= minimum.y - screenTolerance &&
            worldPoint.y <= maximum.y + screenTolerance) {
            return patch.id;
        }
    }
    return 0;
}

int App::pickEntity2D(const Vec2& worldPoint) const {
    const float radius = S(10.0f) / std::max(view2DZoom_, 1e-4f);
    const float radiusSquared = radius * radius;
    const Entity* world = map_.worldEntity();
    int bestId = 0;
    float bestDistance = radiusSquared;
    for (const Entity& entity : map_.entities) {
        if (world != nullptr && entity.id == world->id) {
            continue;
        }
        Vec3 origin;
        if (!entityOriginForDisplay(entity, origin)) {
            continue;
        }
        const float dx = origin.x - worldPoint.x;
        const float dy = origin.y - worldPoint.y;
        const float distance = dx * dx + dy * dy;
        if (distance <= bestDistance) {
            bestDistance = distance;
            bestId = entity.id;
        }
    }
    return bestId;
}

App::FaceHit App::pickFace(const ViewportRect& rect, const ImVec2& mouse) const {
    FaceHit result;
    if (rect.width < 2.0f || rect.height < 2.0f || !pointInRect(rect, mouse)) {
        return result;
    }
    const Vec2 local(mouse.x - rect.x, mouse.y - rect.y);
    const Ray ray =
        camera_.rayThroughViewport(local, Vec2(rect.width, rect.height));
    float closest = std::numeric_limits<float>::max();

    auto acceptBrushHit = [&](int brushId, int faceIndex, float distance) {
        if (distance < closest) {
            closest = distance;
            result.hit = true;
            result.brushId = brushId;
            result.faceIndex = faceIndex;
            result.patchId = 0;
            result.distance = distance;
        }
    };
    auto acceptPatchHit = [&](int patchId, float distance) {
        if (distance < closest) {
            closest = distance;
            result.hit = true;
            result.brushId = 0;
            result.faceIndex = -1;
            result.patchId = patchId;
            result.distance = distance;
        }
    };

    for (const Brush& brush : map_.brushes) {
        for (size_t faceIndex = 0; faceIndex < brush.faces.size(); ++faceIndex) {
            const Face& face = brush.faces[faceIndex];
            if (face.displacement.enabled &&
                !face.displacement.triangleIndices.empty() &&
                face.displacement.gridPoints.size() >= 3) {
                const auto& points = face.displacement.gridPoints;
                const auto& indices = face.displacement.triangleIndices;
                for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                    const int ia = indices[i];
                    const int ib = indices[i + 1];
                    const int ic = indices[i + 2];
                    if (ia < 0 || ib < 0 || ic < 0 ||
                        ia >= static_cast<int>(points.size()) ||
                        ib >= static_cast<int>(points.size()) ||
                        ic >= static_cast<int>(points.size())) {
                        continue;
                    }
                    float distance = 0.0f;
                    if (intersectRayTriangle(ray, points[static_cast<size_t>(ia)],
                                             points[static_cast<size_t>(ib)],
                                             points[static_cast<size_t>(ic)], distance)) {
                        acceptBrushHit(brush.id, static_cast<int>(faceIndex), distance);
                    }
                }
                continue;
            }
            if (face.polygon.size() < 3) {
                continue;
            }
            const std::vector<int> indices = triangulatePolygon(face.polygon, face.normal);
            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                const int ia = indices[i];
                const int ib = indices[i + 1];
                const int ic = indices[i + 2];
                if (ia < 0 || ib < 0 || ic < 0 ||
                    ia >= static_cast<int>(face.polygon.size()) ||
                    ib >= static_cast<int>(face.polygon.size()) ||
                    ic >= static_cast<int>(face.polygon.size())) {
                    continue;
                }
                float distance = 0.0f;
                if (intersectRayTriangle(ray, face.polygon[static_cast<size_t>(ia)],
                                         face.polygon[static_cast<size_t>(ib)],
                                         face.polygon[static_cast<size_t>(ic)], distance)) {
                    acceptBrushHit(brush.id, static_cast<int>(faceIndex), distance);
                }
            }
        }
    }

    for (const Patch& patch : map_.patches) {
        if (!patch.valid || patch.vertices.size() < 3 ||
            patch.triangleIndices.size() < 3) {
            continue;
        }
        for (size_t i = 0; i + 2 < patch.triangleIndices.size(); i += 3) {
            const int ia = patch.triangleIndices[i];
            const int ib = patch.triangleIndices[i + 1];
            const int ic = patch.triangleIndices[i + 2];
            if (ia < 0 || ib < 0 || ic < 0 ||
                ia >= static_cast<int>(patch.vertices.size()) ||
                ib >= static_cast<int>(patch.vertices.size()) ||
                ic >= static_cast<int>(patch.vertices.size())) {
                continue;
            }
            float distance = 0.0f;
            if (intersectRayTriangle(ray, patch.vertices[static_cast<size_t>(ia)],
                                     patch.vertices[static_cast<size_t>(ib)],
                                     patch.vertices[static_cast<size_t>(ic)], distance)) {
                acceptPatchHit(patch.id, distance);
            }
        }
    }

    if (result.hit) {
        result.position = ray.origin + ray.direction * result.distance;
    }
    return result;
}

bool App::selectedTransformCenter(Vec3& center) const {
    if (const Brush* brush = map_.brushById(selectedBrushId_)) {
        if (brush->bounds.valid()) {
            center = brush->bounds.center();
            return true;
        }
    }
    if (const Patch* patch = map_.patchById(selectedPatchId_)) {
        if (patch->bounds.valid()) {
            center = patch->bounds.center();
            return true;
        }
    }
    if (const Entity* entity = map_.entityById(selectedEntityId_)) {
        Vec3 origin;
        if (entityOriginForDisplay(*entity, origin)) {
            center = origin;
            return true;
        }
        const AABB bounds = map_.entityBounds(entity->id);
        if (bounds.valid()) {
            center = bounds.center();
            return true;
        }
    }
    return false;
}

bool App::selectionCanRotate() const {
    return selectedBrushId_ != 0 || selectedPatchId_ != 0 || selectedEntityId_ != 0;
}

void App::transformSelectionByDelta(const Vec3& delta) {
    if (lengthSquared(delta) < 1e-8f) {
        return;
    }
    if (selectedBrushId_ != 0) {
        if (Brush* brush = map_.brushById(selectedBrushId_)) {
            translateBrush(*brush, delta);
        }
    } else if (selectedPatchId_ != 0) {
        if (Patch* patch = map_.patchById(selectedPatchId_)) {
            translatePatch(*patch, delta);
        }
    } else if (selectedEntityId_ != 0) {
        translateEntity(map_, selectedEntityId_, delta);
    }
}

void App::rotateSelectionByAngle(const Vec3& center, const Vec3& axis, float snapped) {
    if (std::fabs(snapped) < 1e-6f) {
        return;
    }
    if (selectedBrushId_ != 0) {
        if (Brush* brush = map_.brushById(selectedBrushId_)) {
            rotateBrush(*brush, center, axis, snapped);
        }
    } else if (selectedPatchId_ != 0) {
        if (Patch* patch = map_.patchById(selectedPatchId_)) {
            rotatePatch(*patch, center, axis, snapped);
        }
    } else if (selectedEntityId_ != 0) {
        rotateEntity(map_, selectedEntityId_, center, axis, snapped);
    }
}

int App::pickEntity3D(const ViewportRect& rect, const ImVec2& mouse,
                      float maxDistance) const {
    int bestId = 0;
    float bestDepth = maxDistance;
    const float radius = S(11.0f);
    const float radiusSquared = radius * radius;
    const Entity* world = map_.worldEntity();
    for (const Entity& entity : map_.entities) {
        if (world != nullptr && entity.id == world->id) {
            continue;
        }
        Vec3 origin;
        if (!entityOriginForDisplay(entity, origin)) {
            continue;
        }
        ImVec2 screen;
        if (!projectWorldToScreen(origin, rect, screen)) {
            continue;
        }
        const float dx = mouse.x - screen.x;
        const float dy = mouse.y - screen.y;
        if (dx * dx + dy * dy > radiusSquared) {
            continue;
        }
        const float depth = length(origin - camera_.position);
        if (depth < bestDepth) {
            bestDepth = depth;
            bestId = entity.id;
        }
    }
    return bestId;
}

void App::interact3D(const ViewportRect& rect, bool hovered) {
    ImGuiIO& io = ImGui::GetIO();
    cursorIn3D_ = hovered;
    if (rect.width < 2.0f || rect.height < 2.0f) {
        return;
    }
    const bool contentHovered = hovered && io.MousePos.y > rect.y + S(24.0f);
    bool consumedClick = false;

    if (transformDragActive_) {
        updateTransformDrag(rect, io.MousePos);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            finishTransformDrag(false);
        }
        consumedClick = true;
    } else {
        const bool gizmoTool = tool_ == Tool::Move || tool_ == Tool::Rotate;
        if (!looking3D_ && gizmoTool && selectionCanRotate() && contentHovered) {
            updateTransformHover(rect, io.MousePos);
        } else {
            hoveredGizmoAxis_ = -1;
        }
        if (!looking3D_ && contentHovered && hoveredGizmoAxis_ >= 0 &&
            ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            consumedClick = beginTransformDrag(rect, io.MousePos);
        }
    }

    if (contentHovered && !transformDragActive_ &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !looking3D_ && !consumedClick) {
        const FaceHit hit = pickFace(rect, io.MousePos);
        const int entityHit = pickEntity3D(
            rect, io.MousePos,
            hit.hit ? hit.distance : std::numeric_limits<float>::max());
        if (entityHit != 0) {
            selectEntity(entityHit);
            if (const Entity* entity = map_.entityById(entityHit)) {
                setStatus("Selected entity #" + std::to_string(entity->id) + " (" +
                              entity->classname() + ").",
                          ToastKind::Info);
            }
        } else if (hit.hit) {
            if (hit.patchId != 0) {
                selectPatch(hit.patchId);
                if (const Patch* patch = map_.patchById(hit.patchId)) {
                    setStatus("Selected patch #" + std::to_string(patch->id) + " (" +
                                  displayTextureName(patch->texture) + ").",
                              ToastKind::Info);
                }
            } else {
                selectBrush(hit.brushId, hit.faceIndex);
                if (const Brush* brush = map_.brushById(hit.brushId)) {
                    if (hit.faceIndex >= 0 &&
                        hit.faceIndex < static_cast<int>(brush->faces.size())) {
                        setStatus("Selected brush #" + std::to_string(hit.brushId) +
                                      ", face " +
                                      faceSummary(brush->faces[hit.faceIndex]) + ".",
                                  ToastKind::Info);
                    }
                }
            }
        } else {
            clearSelection();
        }
    }

    if (contentHovered && !transformDragActive_ &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        looking3D_ = true;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        looking3D_ = false;
    }

    if (looking3D_) {
        camera_.yaw -= io.MouseDelta.x * 0.13f;
        camera_.pitch -= io.MouseDelta.y * 0.13f;
        camera_.clampPitch();

        Vec3 movement;
        if (ImGui::IsKeyDown(ImGuiKey_W)) {
            movement += camera_.forward();
        }
        if (ImGui::IsKeyDown(ImGuiKey_S)) {
            movement -= camera_.forward();
        }
        if (ImGui::IsKeyDown(ImGuiKey_D)) {
            movement += camera_.right();
        }
        if (ImGui::IsKeyDown(ImGuiKey_A)) {
            movement -= camera_.right();
        }
        if (ImGui::IsKeyDown(ImGuiKey_E)) {
            movement += Vec3{0.0f, 0.0f, 1.0f};
        }
        if (ImGui::IsKeyDown(ImGuiKey_Q)) {
            movement -= Vec3{0.0f, 0.0f, 1.0f};
        }
        if (lengthSquared(movement) > 1e-6f) {
            const float speed = flySpeed_ * (io.KeyShift ? 3.2f : 1.0f);
            camera_.position += normalize(movement) * speed * io.DeltaTime;
        }
    }

    if (contentHovered && io.MouseWheel != 0.0f && !looking3D_ &&
        !transformDragActive_) {
        camera_.position += camera_.forward() *
                            (io.MouseWheel * std::max(flySpeed_ * 0.22f, 32.0f));
    }

    if (hoveredGizmoAxis_ >= 0 && !looking3D_) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    } else if (transformDragActive_) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    }

    if (contentHovered && !looking3D_ && !transformDragActive_ && hoveredGizmoAxis_ < 0 &&
        !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const FaceHit hit = pickFace(rect, io.MousePos);
        const int entityHit = pickEntity3D(
            rect, io.MousePos,
            hit.hit ? hit.distance : std::numeric_limits<float>::max());
        hoveredEntityId_ = entityHit;
        if (entityHit != 0) {
            hoveredBrushId_ = 0;
            hoveredFace_ = -1;
            hoveredPatchId_ = 0;
        } else if (hit.hit && hit.patchId != 0) {
            hoveredBrushId_ = 0;
            hoveredFace_ = -1;
            hoveredPatchId_ = hit.patchId;
        } else {
            hoveredBrushId_ = hit.hit ? hit.brushId : 0;
            hoveredFace_ = hit.hit ? hit.faceIndex : -1;
            hoveredPatchId_ = 0;
        }
    } else if (!contentHovered || hoveredGizmoAxis_ >= 0 || looking3D_) {
        hoveredBrushId_ = 0;
        hoveredFace_ = -1;
        hoveredEntityId_ = 0;
        hoveredPatchId_ = 0;
    }
}

void App::draw3DOverlay(const ViewportRect& rect, bool hovered) {
    if (rect.width < 2.0f || rect.height < 2.0f) {
        return;
    }
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 paneMin(rect.x, rect.y);
    const ImVec2 paneMax(rect.x + rect.width, rect.y + rect.height);

    drawList->PushClipRect(paneMin, paneMax, true);

    if (map_.brushes.empty() && map_.patches.empty() && map_.entities.size() <= 1) {
        const char* title = "Your map is empty";
        const char* hint = "Choose the Box tool (B) and drag in the Top view.";
        ImFont* bold = theme::boldFont != nullptr ? theme::boldFont : ImGui::GetFont();
        ImFont* regular = theme::regularFont != nullptr ? theme::regularFont : ImGui::GetFont();
        const float titleSize = S(18.0f);
        const float hintSize = S(13.0f);
        const ImVec2 titleExtent = bold->CalcTextSizeA(titleSize, FLT_MAX, 0.0f, title);
        const ImVec2 hintExtent = regular->CalcTextSizeA(hintSize, FLT_MAX, 0.0f, hint);
        const ImVec2 center((paneMin.x + paneMax.x) * 0.5f,
                            (paneMin.y + paneMax.y) * 0.5f);
        drawList->AddText(bold, titleSize,
                          ImVec2(center.x - titleExtent.x * 0.5f,
                                 center.y - titleExtent.y - S(5.0f)),
                          theme::textU32, title);
        drawList->AddText(regular, hintSize,
                          ImVec2(center.x - hintExtent.x * 0.5f, center.y + S(5.0f)),
                          theme::textMutedU32, hint);
    }

    if (looking3D_) {
        const ImVec2 center((paneMin.x + paneMax.x) * 0.5f,
                            (paneMin.y + paneMax.y) * 0.5f);
        drawList->AddCircle(center, S(5.0f), IM_COL32(255, 190, 130, 210), 16, 1.2f);
        drawList->AddCircleFilled(center, S(1.5f), theme::accentU32, 8);
        drawList->AddLine(ImVec2(center.x - S(12.0f), center.y),
                          ImVec2(center.x - S(7.0f), center.y),
                          IM_COL32(255, 190, 130, 160));
        drawList->AddLine(ImVec2(center.x + S(7.0f), center.y),
                          ImVec2(center.x + S(12.0f), center.y),
                          IM_COL32(255, 190, 130, 160));
        drawList->AddLine(ImVec2(center.x, center.y - S(12.0f)),
                          ImVec2(center.x, center.y - S(7.0f)),
                          IM_COL32(255, 190, 130, 160));
        drawList->AddLine(ImVec2(center.x, center.y + S(7.0f)),
                          ImVec2(center.x, center.y + S(12.0f)),
                          IM_COL32(255, 190, 130, 160));
    }

    drawTransformGizmo(drawList, rect);

    const Entity* world = map_.worldEntity();
    for (const Entity& entity : map_.entities) {
        if (world != nullptr && entity.id == world->id) {
            continue;
        }
        Vec3 origin;
        if (!entityOriginForDisplay(entity, origin)) {
            continue;
        }
        ImVec2 screen;
        if (!projectWorldToScreen(origin, rect, screen)) {
            continue;
        }
        if (screen.x < paneMin.x || screen.x > paneMax.x || screen.y < paneMin.y ||
            screen.y > paneMax.y) {
            continue;
        }
        const bool selected = entity.id == selectedEntityId_;
        const bool hoveredEntity = entity.id == hoveredEntityId_;
        const std::string className = entity.classname();
        const std::string label =
            className + (selected || hoveredEntity ? " #" + std::to_string(entity.id)
                                                   : std::string());
        const ImU32 color = selected ? theme::accentU32
                                     : (hoveredEntity ? IM_COL32(200, 236, 255, 255)
                                                      : IM_COL32(150, 210, 250, 185));
        const ImVec2 textPosition(screen.x + S(9.0f), screen.y - S(19.0f));
        if (selected || hoveredEntity) {
            const ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
            drawList->AddRectFilled(
                ImVec2(textPosition.x - S(3.0f), textPosition.y - S(1.0f)),
                ImVec2(textPosition.x + textSize.x + S(3.0f),
                       textPosition.y + textSize.y + S(1.0f)),
                IM_COL32(13, 16, 20, 205), S(2.0f));
        }
        drawList->AddText(textPosition, color, label.c_str());
    }

    if (hovered && !looking3D_ &&
        (hoveredBrushId_ != 0 || hoveredEntityId_ != 0 || hoveredPatchId_ != 0)) {
        std::string title;
        std::string subtitle;
        if (const Patch* patch = map_.patchById(hoveredPatchId_)) {
            title = "Patch #" + std::to_string(patch->id);
            subtitle = displayTextureName(patch->texture) + "  " +
                       std::to_string(patch->width) + "x" + std::to_string(patch->height);
        } else if (const Brush* brush = map_.brushById(hoveredBrushId_)) {
            title = "Brush #" + std::to_string(brush->id);
            if (hoveredFace_ >= 0 && hoveredFace_ < static_cast<int>(brush->faces.size())) {
                subtitle = faceSummary(brush->faces[hoveredFace_]);
            }
        } else if (const Entity* entity = map_.entityById(hoveredEntityId_)) {
            title = "Entity #" + std::to_string(entity->id);
            subtitle = entity->classname();
            Vec3 origin;
            if (entityOriginForDisplay(*entity, origin)) {
                subtitle += "  at " + formatOriginLabel(origin);
            }
        }
        if (!title.empty()) {
            ImFont* bold = theme::boldFont != nullptr ? theme::boldFont : ImGui::GetFont();
            ImFont* regular = theme::regularFont != nullptr ? theme::regularFont
                                                           : ImGui::GetFont();
            const float titleSize = S(13.0f);
            const float subtitleSize = S(12.0f);
            const ImVec2 titleExtent =
                bold->CalcTextSizeA(titleSize, FLT_MAX, 0.0f, title.c_str());
            const ImVec2 subtitleExtent =
                regular->CalcTextSizeA(subtitleSize, FLT_MAX, 0.0f, subtitle.c_str());
            const ImVec2 tooltipSize(std::max(titleExtent.x, subtitleExtent.x) + S(16.0f),
                                     titleExtent.y + subtitleExtent.y +
                                         (subtitle.empty() ? S(8.0f) : S(12.0f)));
            ImVec2 position = clampTooltipPosition(
                ImVec2(ImGui::GetIO().MousePos.x + S(14.0f),
                       ImGui::GetIO().MousePos.y + S(16.0f)),
                tooltipSize, paneMax);
            drawList->AddRectFilled(position, ImVec2(position.x + tooltipSize.x,
                                                     position.y + tooltipSize.y),
                                    IM_COL32(16, 20, 25, 235), S(4.0f));
            drawList->AddRect(position,
                              ImVec2(position.x + tooltipSize.x,
                                     position.y + tooltipSize.y),
                              IM_COL32(80, 92, 108, 255), S(4.0f));
            drawList->AddText(bold, titleSize,
                              ImVec2(position.x + S(8.0f), position.y + S(4.0f)),
                              theme::textU32, title.c_str());
            if (!subtitle.empty()) {
                drawList->AddText(
                    regular, subtitleSize,
                    ImVec2(position.x + S(8.0f), position.y + S(6.0f) + titleExtent.y),
                    theme::textMutedU32, subtitle.c_str());
            }
        }
    }

    drawList->PopClipRect();

    std::string info;
    if (transformDragActive_) {
        info = transformRotating_ ? "Release: apply rotation   Esc: cancel"
                                  : "Release: apply move   Esc: cancel";
    } else if (const Entity* entity = map_.entityById(selectedEntityId_)) {
        info = "Entity: " + entity->classname() + "   F frame   Del delete";
    } else if (tool_ == Tool::Move) {
        info = selectionCanRotate()
                   ? "Drag X/Y/Z arrows - snap " + compactNumber(snap_)
                   : "Select a brush, patch or entity, then drag a gizmo axis";
    } else if (tool_ == Tool::Rotate) {
        info = selectionCanRotate()
                   ? "Drag an axis ring - 15 deg steps (Shift 1)"
                   : "Select a brush, patch or entity, then drag a ring";
    } else {
        info = hovered ? "LMB select   RMB look" : "RMB look   WASD fly";
    }
    drawPaneBorder(drawList, rect, hovered);
    drawPaneHeader(drawList, paneMin, ImVec2(paneMax.x, paneMin.y + S(24.0f)),
                   "3D VIEW", info.c_str(), true);
}

AABB App::mapBounds() const {
    AABB bounds;
    for (const Brush& brush : map_.brushes) {
        if (!brush.bounds.valid()) {
            continue;
        }
        bounds.expand(brush.bounds.minimum);
        bounds.expand(brush.bounds.maximum);
    }
    for (const Patch& patch : map_.patches) {
        if (!patch.bounds.valid()) {
            continue;
        }
        bounds.expand(patch.bounds.minimum);
        bounds.expand(patch.bounds.maximum);
    }
    for (const Entity& entity : map_.entities) {
        const AABB entityBox = map_.entityBounds(entity.id);
        if (entityBox.valid()) {
            bounds.expand(entityBox.minimum);
            bounds.expand(entityBox.maximum);
            continue;
        }
        if (!isPointEntity(entity)) {
            continue;
        }
        Vec3 origin;
        if (!parseEntityOrigin(entity, origin)) {
            continue;
        }
        const Vec3 padding{16.0f, 16.0f, 16.0f};
        bounds.expand(origin - padding);
        bounds.expand(origin + padding);
    }
    return bounds;
}

AABB App::selectionBounds() const {
    if (const Brush* brush = map_.brushById(selectedBrushId_)) {
        if (brush->bounds.valid()) {
            return brush->bounds;
        }
    }
    if (const Patch* patch = map_.patchById(selectedPatchId_)) {
        if (patch->bounds.valid()) {
            return patch->bounds;
        }
    }
    if (const Entity* entity = map_.entityById(selectedEntityId_)) {
        const AABB entityBox = map_.entityBounds(entity->id);
        if (entityBox.valid()) {
            AABB bounds = entityBox;
            const Vec3 padding{8.0f, 8.0f, 8.0f};
            bounds.minimum -= padding;
            bounds.maximum += padding;
            return bounds;
        }
        Vec3 origin;
        if (parseEntityOrigin(*entity, origin)) {
            AABB bounds;
            const Vec3 padding{32.0f, 32.0f, 32.0f};
            bounds.expand(origin - padding);
            bounds.expand(origin + padding);
            return bounds;
        }
    }
    return mapBounds();
}

void App::fitTopView(const AABB& bounds) {
    if (!bounds.valid()) {
        return;
    }
    view2DCenter_ = Vec2(bounds.center().x, bounds.center().y);
    const float worldWidth = std::max(bounds.size().x, 32.0f);
    const float worldDepth = std::max(bounds.size().y, 32.0f);
    const float paneWidth = rect2D_.width > 2.0f ? rect2D_.width : 900.0f;
    const float paneHeight = rect2D_.height > 2.0f ? rect2D_.height : 540.0f;
    const float contentWidth = std::max(S(80.0f), paneWidth - S(20.0f));
    const float contentHeight = std::max(S(60.0f), paneHeight - S(32.0f));
    view2DZoom_ =
        std::min(contentWidth / worldWidth, contentHeight / worldDepth) * 0.94f;
    view2DZoom_ = clampf(view2DZoom_, 0.015f, 12.0f);
}

void App::frameAll(bool resetOrientation) {
    AABB bounds = mapBounds();
    if (!bounds.valid()) {
        bounds.expand(Vec3{-256.0f, -256.0f, 0.0f});
        bounds.expand(Vec3{256.0f, 256.0f, 128.0f});
    }
    const float aspect = rect3D_.height > 2.0f
                             ? rect3D_.width / std::max(rect3D_.height, 1.0f)
                             : 1.0f;
    if (resetOrientation) {
        camera_.resetAt(bounds, aspect);
    } else {
        camera_.frame(bounds, aspect);
    }
    fitTopView(bounds);
}

void App::frameSelection() {
    AABB bounds = selectionBounds();
    if (!bounds.valid()) {
        frameAll(false);
        return;
    }
    const float aspect = rect3D_.height > 2.0f
                             ? rect3D_.width / std::max(rect3D_.height, 1.0f)
                             : 1.0f;
    camera_.frame(bounds, aspect);
    fitTopView(bounds);
}

// ---------------------------------------------------------------------------
// 2D / 3D transform gizmos
// ---------------------------------------------------------------------------

bool App::projectWorldToScreen(const Vec3& point, const ViewportRect& rect,
                               ImVec2& screen) const {
    if (rect.width < 2.0f || rect.height < 2.0f) {
        return false;
    }
    float viewW = 0.0f;
    const Vec3 viewPoint = transformPoint(camera_.viewMatrix(), point, viewW);
    float clipW = 0.0f;
    const Mat4 projection =
        camera_.projectionMatrix(rect.width / std::max(rect.height, 1.0f));
    const Vec3 clipPoint = transformPoint(projection, viewPoint, clipW);
    if (clipW <= 0.0001f || !std::isfinite(clipW)) {
        return false;
    }
    const float ndcX = clipPoint.x / clipW;
    const float ndcY = clipPoint.y / clipW;
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY)) {
        return false;
    }
    screen.x = rect.x + (ndcX * 0.5f + 0.5f) * rect.width;
    screen.y = rect.y + (1.0f - (ndcY * 0.5f + 0.5f)) * rect.height;
    return true;
}

Ray App::mouseRay(const ViewportRect& rect, const ImVec2& mouse) const {
    const Vec2 local(mouse.x - rect.x, mouse.y - rect.y);
    return camera_.rayThroughViewport(local, Vec2(rect.width, rect.height));
}

float App::gizmoWorldSize(const Vec3& center) const {
    const float distanceToCamera = length(center - camera_.position);
    const float size =
        std::tan(radians(camera_.fovY) * 0.5f) * distanceToCamera * 0.34f;
    return clampf(size, 6.0f, 8192.0f);
}

void App::updateTransformHover(const ViewportRect& rect, const ImVec2& mouse) {
    hoveredGizmoAxis_ = -1;
    if (transformDragActive_ || (tool_ != Tool::Move && tool_ != Tool::Rotate)) {
        return;
    }
    Vec3 center;
    if (!selectionCanRotate() || !selectedTransformCenter(center)) {
        return;
    }
    const float size = gizmoWorldSize(center);
    ImVec2 centerScreen;
    if (!projectWorldToScreen(center, rect, centerScreen)) {
        return;
    }

    if (tool_ == Tool::Move) {
        const float centerRadius = S(9.0f);
        if (distanceToSegmentSquared(mouse, centerScreen, centerScreen) <=
            centerRadius * centerRadius) {
            hoveredGizmoAxis_ = 3;
            return;
        }
        float best = S(7.0f) * S(7.0f);
        for (int axis = 0; axis < 3; ++axis) {
            ImVec2 tipScreen;
            if (!projectWorldToScreen(center + axisDirection(axis) * size, rect,
                                      tipScreen)) {
                continue;
            }
            const float distance = distanceToSegmentSquared(mouse, centerScreen, tipScreen);
            if (distance < best) {
                best = distance;
                hoveredGizmoAxis_ = axis;
            }
        }
        return;
    }

    float best = S(7.0f) * S(7.0f);
    for (int axis = 0; axis < 3; ++axis) {
        Vec3 u;
        Vec3 v;
        axisBasis(axis, u, v);
        const float radius = size * 0.9f;
        constexpr int kSegments = 48;
        bool hasPrevious = false;
        ImVec2 previous;
        for (int segment = 0; segment <= kSegments; ++segment) {
            const float angle =
                (2.0f * kPi * static_cast<float>(segment)) / static_cast<float>(kSegments);
            const Vec3 point = center +
                               (u * std::cos(angle) + v * std::sin(angle)) * radius;
            ImVec2 screen;
            if (!projectWorldToScreen(point, rect, screen)) {
                hasPrevious = false;
                continue;
            }
            if (hasPrevious) {
                const float distance =
                    distanceToSegmentSquared(mouse, previous, screen);
                if (distance < best) {
                    best = distance;
                    hoveredGizmoAxis_ = axis;
                }
            }
            previous = screen;
            hasPrevious = true;
        }
    }
}

bool App::beginTransformDrag(const ViewportRect& rect, const ImVec2& mouse) {
    if (hoveredGizmoAxis_ < 0 || (tool_ != Tool::Move && tool_ != Tool::Rotate)) {
        return false;
    }
    Vec3 center;
    if (!selectedTransformCenter(center)) {
        return false;
    }
    if (selectedBrushId_ != 0) {
        const Brush* brush = map_.brushById(selectedBrushId_);
        if (brush == nullptr) {
            return false;
        }
        transformTarget_ = TransformTarget::Brush;
        transformTargetId_ = brush->id;
        transformOriginal_ = *brush;
    } else if (selectedPatchId_ != 0) {
        const Patch* patch = map_.patchById(selectedPatchId_);
        if (patch == nullptr) {
            return false;
        }
        transformTarget_ = TransformTarget::Patch;
        transformTargetId_ = patch->id;
        transformOriginalPatch_ = *patch;
    } else if (selectedEntityId_ != 0) {
        const Entity* entity = map_.entityById(selectedEntityId_);
        if (entity == nullptr || entity == map_.worldEntity()) {
            return false;
        }
        transformTarget_ = TransformTarget::Entity;
        transformTargetId_ = entity->id;
        transformEntityOriginal_ = map_;
    } else {
        return false;
    }

    transformRotating_ = tool_ == Tool::Rotate;
    transformAxis_ = hoveredGizmoAxis_;
    transformCenter_ = center;
    transformGizmoSize_ = gizmoWorldSize(transformCenter_);
    transformMoveDelta_ = {};
    transformAngle_ = 0.0f;
    transformRawAngle_ = 0.0f;
    transformHistoryPushed_ = false;
    transformMoved_ = false;

    const Ray ray = mouseRay(rect, mouse);
    if (transformRotating_) {
        ImVec2 centerScreen;
        if (!projectWorldToScreen(transformCenter_, rect, centerScreen)) {
            return false;
        }
        transformLastAngle_ =
            std::atan2(mouse.y - centerScreen.y, mouse.x - centerScreen.x);
    } else if (transformAxis_ == 3) {
        if (!rayPlanePoint(ray, transformCenter_, Vec3{0.0f, 0.0f, 1.0f},
                           transformStartPoint_)) {
            return false;
        }
    } else {
        if (!closestLineParameter(ray, transformCenter_,
                                  axisDirection(transformAxis_),
                                  transformStartParameter_)) {
            return false;
        }
    }

    transformDragActive_ = true;
    setStatus(transformRotating_
                  ? "Rotate: drag around the axis ring. Shift for 1 degree steps."
                  : "Move: drag an axis arrow or the XY handle. Shift for free snapping.");
    return true;
}

void App::updateTransformDrag(const ViewportRect& rect, const ImVec2& mouse) {
    if (!transformDragActive_) {
        return;
    }
    auto targetExists = [&]() {
        switch (transformTarget_) {
        case TransformTarget::Brush:
            return map_.brushById(transformTargetId_) != nullptr;
        case TransformTarget::Patch:
            return map_.patchById(transformTargetId_) != nullptr;
        case TransformTarget::Entity:
            return map_.entityById(transformTargetId_) != nullptr;
        default:
            return false;
        }
    };
    if (!targetExists()) {
        transformDragActive_ = false;
        return;
    }

    auto restoreTarget = [&]() {
        switch (transformTarget_) {
        case TransformTarget::Brush:
            if (Brush* brush = map_.brushById(transformTargetId_)) {
                *brush = transformOriginal_;
            }
            break;
        case TransformTarget::Patch:
            if (Patch* patch = map_.patchById(transformTargetId_)) {
                *patch = transformOriginalPatch_;
            }
            break;
        case TransformTarget::Entity:
            map_ = transformEntityOriginal_;
            break;
        default:
            break;
        }
    };
    const char* targetNoun = transformTarget_ == TransformTarget::Brush
                                 ? "brush"
                                 : (transformTarget_ == TransformTarget::Patch ? "patch"
                                                                              : "entity");

    const ImGuiIO& io = ImGui::GetIO();
    const Ray ray = mouseRay(rect, mouse);

    if (transformRotating_) {
        ImVec2 centerScreen;
        if (!projectWorldToScreen(transformCenter_, rect, centerScreen)) {
            return;
        }
        const float current =
            std::atan2(mouse.y - centerScreen.y, mouse.x - centerScreen.x);
        const float delta = shortestAngleDelta(current, transformLastAngle_);
        transformLastAngle_ = current;
        transformRawAngle_ += degrees(delta);

        const float step = io.KeyShift ? 1.0f : 15.0f;
        const float snapped = std::round(transformRawAngle_ / step) * step;
        if (std::fabs(snapped - transformAngle_) < 0.001f) {
            return;
        }
        transformAngle_ = snapped;
        if (std::fabs(snapped) < 0.001f) {
            restoreTarget();
            transformMoved_ = false;
            return;
        }
        if (!transformHistoryPushed_) {
            beginEdit(std::string("Rotate ") + targetNoun);
            transformHistoryPushed_ = true;
        }
        restoreTarget();
        rotateSelectionByAngle(transformCenter_, axisDirection(transformAxis_), snapped);
        transformMoved_ = true;
        map_.modified = true;
        setStatus(std::string("Rotate ") + axisName(transformAxis_) + ": " +
                      compactNumber(snapped) + " deg",
                  ToastKind::Success);
        return;
    }

    Vec3 delta;
    if (transformAxis_ == 3) {
        Vec3 point;
        if (!rayPlanePoint(ray, transformCenter_, Vec3{0.0f, 0.0f, 1.0f}, point)) {
            return;
        }
        const float step = std::max(snap_, 0.01f);
        delta.x = std::round((point.x - transformStartPoint_.x) / step) * step;
        delta.y = std::round((point.y - transformStartPoint_.y) / step) * step;
    } else {
        float parameter = 0.0f;
        if (!closestLineParameter(ray, transformCenter_,
                                  axisDirection(transformAxis_), parameter)) {
            return;
        }
        const float step = io.KeyShift ? 1.0f : std::max(snap_, 0.01f);
        const float snapped =
            std::round((parameter - transformStartParameter_) / step) * step;
        delta = axisDirection(transformAxis_) * snapped;
    }

    if (std::fabs(delta.x - transformMoveDelta_.x) < 0.001f &&
        std::fabs(delta.y - transformMoveDelta_.y) < 0.001f &&
        std::fabs(delta.z - transformMoveDelta_.z) < 0.001f) {
        return;
    }
    transformMoveDelta_ = delta;
    if (lengthSquared(delta) < 1e-8f) {
        restoreTarget();
        transformMoved_ = false;
        return;
    }
    if (!transformHistoryPushed_) {
        beginEdit(std::string("Move ") + targetNoun);
        transformHistoryPushed_ = true;
    }
    restoreTarget();
    transformSelectionByDelta(delta);
    transformMoved_ = true;
    map_.modified = true;
    setStatus("Move: " + compactNumber(delta.x) + ", " + compactNumber(delta.y) + ", " +
                  compactNumber(delta.z) + " units",
              ToastKind::Success);
}

void App::finishTransformDrag(bool cancel) {
    if (!transformDragActive_) {
        return;
    }
    const bool wasRotating = transformRotating_;
    auto restoreTarget = [&]() {
        switch (transformTarget_) {
        case TransformTarget::Brush:
            if (Brush* brush = map_.brushById(transformTargetId_)) {
                *brush = transformOriginal_;
            }
            break;
        case TransformTarget::Patch:
            if (Patch* patch = map_.patchById(transformTargetId_)) {
                *patch = transformOriginalPatch_;
            }
            break;
        case TransformTarget::Entity:
            map_ = transformEntityOriginal_;
            break;
        default:
            break;
        }
    };
    const char* targetNoun = transformTarget_ == TransformTarget::Brush
                                 ? "brush"
                                 : (transformTarget_ == TransformTarget::Patch ? "patch"
                                                                              : "entity");

    const bool changed =
        transformMoved_ && (wasRotating ? std::fabs(transformAngle_) > 0.001f
                                        : lengthSquared(transformMoveDelta_) > 1e-8f);
    if (cancel || !changed) {
        restoreTarget();
        if (transformHistoryPushed_) {
            discardPendingEdit();
        }
        if (cancel) {
            setStatus("Transform cancelled.");
        }
        refreshModifiedFlag();
    } else if (wasRotating) {
        setStatus(std::string("Rotated ") + targetNoun + " #" +
                      std::to_string(transformTargetId_) + " by " +
                      compactNumber(transformAngle_) + " deg on " +
                      axisName(transformAxis_) + ".",
                  ToastKind::Success);
    } else {
        setStatus(std::string("Moved ") + targetNoun + " #" +
                      std::to_string(transformTargetId_) + " by " +
                      compactNumber(transformMoveDelta_.x) + ", " +
                      compactNumber(transformMoveDelta_.y) + ", " +
                      compactNumber(transformMoveDelta_.z) + " units.",
                  ToastKind::Success);
    }

    transformDragActive_ = false;
    transformRotating_ = false;
    transformAxis_ = -1;
    transformTarget_ = TransformTarget::None;
    transformTargetId_ = 0;
    transformHistoryPushed_ = false;
    transformMoved_ = false;
    transformMoveDelta_ = {};
    transformAngle_ = 0.0f;
    transformRawAngle_ = 0.0f;
    hoveredGizmoAxis_ = -1;
}

void App::drawTransformGizmo(ImDrawList* drawList, const ViewportRect& rect) {
    if (drawList == nullptr || rect.width < 2.0f || rect.height < 2.0f) {
        return;
    }
    const bool rotating =
        transformDragActive_ ? transformRotating_ : tool_ == Tool::Rotate;
    if (!transformDragActive_ && tool_ != Tool::Move && tool_ != Tool::Rotate) {
        return;
    }
    if (!selectionCanRotate()) {
        return;
    }
    Vec3 center = transformCenter_;
    if (!transformDragActive_ && !selectedTransformCenter(center)) {
        return;
    }
    const float size =
        transformDragActive_ ? transformGizmoSize_ : gizmoWorldSize(center);
    const int focusAxis = transformDragActive_ ? transformAxis_ : hoveredGizmoAxis_;
    ImVec2 centerScreen;
    if (!projectWorldToScreen(center, rect, centerScreen)) {
        return;
    }

    if (!rotating) {
        for (int axis = 0; axis < 3; ++axis) {
            ImVec2 tip;
            if (!projectWorldToScreen(center + axisDirection(axis) * size, rect, tip)) {
                continue;
            }
            const ImU32 color = axisColor(axis, axis == focusAxis);
            drawList->AddLine(centerScreen, tip, color, axis == focusAxis ? 2.4f : 1.7f);
            const float dx = tip.x - centerScreen.x;
            const float dy = tip.y - centerScreen.y;
            const float lengthPixels = std::sqrt(dx * dx + dy * dy);
            if (lengthPixels > 4.0f) {
                const float ux = dx / lengthPixels;
                const float uy = dy / lengthPixels;
                const ImVec2 base(tip.x - ux * S(9.0f), tip.y - uy * S(9.0f));
                drawList->AddTriangleFilled(
                    tip, ImVec2(base.x - uy * S(4.0f), base.y + ux * S(4.0f)),
                    ImVec2(base.x + uy * S(4.0f), base.y - ux * S(4.0f)), color);
                const char* label = axisName(axis);
                drawList->AddText(ImVec2(tip.x + ux * S(6.0f) + S(2.0f),
                                         tip.y + uy * S(6.0f) - S(7.0f)),
                                  color, label);
            }
        }
        const ImU32 centerColor = axisColor(3, focusAxis == 3);
        drawList->AddRectFilled(
            ImVec2(centerScreen.x - S(5.0f), centerScreen.y - S(5.0f)),
            ImVec2(centerScreen.x + S(5.0f), centerScreen.y + S(5.0f)), centerColor,
            S(1.5f));
        drawList->AddRect(
            ImVec2(centerScreen.x - S(5.0f), centerScreen.y - S(5.0f)),
            ImVec2(centerScreen.x + S(5.0f), centerScreen.y + S(5.0f)),
            IM_COL32(20, 24, 30, 220), S(1.5f));
    } else {
        for (int axis = 0; axis < 3; ++axis) {
            Vec3 u;
            Vec3 v;
            axisBasis(axis, u, v);
            const float radius = size * 0.9f;
            constexpr int kSegments = 64;
            std::vector<ImVec2> points;
            points.reserve(kSegments + 1);
            for (int segment = 0; segment <= kSegments; ++segment) {
                const float angle = (2.0f * kPi * static_cast<float>(segment)) /
                                    static_cast<float>(kSegments);
                const Vec3 point = center +
                                   (u * std::cos(angle) + v * std::sin(angle)) * radius;
                ImVec2 screen;
                if (!projectWorldToScreen(point, rect, screen)) {
                    points.clear();
                    break;
                }
                points.push_back(screen);
            }
            if (points.size() < 2) {
                continue;
            }
            const ImU32 color = axisColor(axis, axis == focusAxis);
            drawList->AddPolyline(points.data(), static_cast<int>(points.size()), color,
                                  ImDrawFlags_Closed, axis == focusAxis ? 2.4f : 1.6f);
            const ImVec2 labelPoint = points[0];
            drawList->AddText(ImVec2(labelPoint.x + S(3.0f), labelPoint.y - S(7.0f)),
                              color, axisName(axis));
        }
    }

    if (transformDragActive_) {
        const std::string label =
            transformRotating_
                ? (axisName(transformAxis_) + std::string("  ") +
                   compactNumber(transformAngle_) + " deg")
                : ("dX " + compactNumber(transformMoveDelta_.x) + "  dY " +
                   compactNumber(transformMoveDelta_.y) + "  dZ " +
                   compactNumber(transformMoveDelta_.z));
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
        ImVec2 position(mouse.x + S(14.0f), mouse.y + S(14.0f));
        position.x = std::min(position.x, rect.x + rect.width - textSize.x - S(18.0f));
        position.y = std::min(position.y, rect.y + rect.height - textSize.y - S(18.0f));
        drawList->AddRectFilled(
            ImVec2(position.x - S(6.0f), position.y - S(3.0f)),
            ImVec2(position.x + textSize.x + S(6.0f), position.y + textSize.y + S(3.0f)),
            IM_COL32(13, 16, 20, 220), S(3.0f));
        drawList->AddText(position, theme::accentU32, label.c_str());
    }
}

bool App::cancelActiveTransforms() {
    bool cancelled = false;

    if (boxDragActive_) {
        boxDragActive_ = false;
        cancelled = true;
    }
    if (moveActive_) {
        if (moveEntity_) {
            map_ = moveEntityOriginal_;
        } else if (movePatch_) {
            if (Patch* patch = map_.patchById(movePatchOriginal_.id)) {
                *patch = movePatchOriginal_;
            }
        } else if (Brush* brush = map_.brushById(moveOriginal_.id)) {
            *brush = moveOriginal_;
        }
        if (moveHistoryPushed_) {
            discardPendingEdit();
        }
        moveActive_ = false;
        movePatch_ = false;
        moveEntity_ = false;
        moveEntityId_ = 0;
        moveHistoryPushed_ = false;
        moveDelta_ = Vec2(0.0f, 0.0f);
        cancelled = true;
    }
    if (rotate2DActive_) {
        if (rotate2DPatch_) {
            if (Patch* patch = map_.patchById(rotate2DOriginalPatch_.id)) {
                *patch = rotate2DOriginalPatch_;
            }
        } else if (Brush* brush = map_.brushById(rotate2DOriginal_.id)) {
            *brush = rotate2DOriginal_;
        }
        if (rotate2DHistoryPushed_) {
            discardPendingEdit();
        }
        rotate2DActive_ = false;
        rotate2DPatch_ = false;
        rotate2DHistoryPushed_ = false;
        rotate2DAngle_ = 0.0f;
        rotate2DRawAngle_ = 0.0f;
        cancelled = true;
    }
    if (transformDragActive_) {
        finishTransformDrag(true);
        cancelled = true;
    }
    hoveredGizmoAxis_ = -1;
    if (cancelled) {
        refreshModifiedFlag();
    }
    return cancelled;
}

void App::drawTextureBrowser(float height) {
    const float startY = ImGui::GetCursorScreenPos().y;
    drawSectionHeader("TEXTURES");

    const float importWidth = S(64.0f);
    const float searchWidth =
        std::max(S(80.0f), ImGui::GetContentRegionAvail().x - importWidth - S(6.0f));
    ImGui::SetNextItemWidth(searchWidth);
    ImGui::InputTextWithHint("##texture_search", "Search PNG textures...", textureSearch_,
                             IM_ARRAYSIZE(textureSearch_));
    ImGui::SameLine();
    if (ImGui::Button("Import", ImVec2(importWidth, 0.0f))) {
        importTexturesWithDialog();
    }
    tooltipText("Import PNG/JPG/TGA/BMP/GIF/PSD/HDR (Ctrl+I) or drop images on the window.");

    const float used = ImGui::GetCursorScreenPos().y - startY;
    const float gridHeight = std::max(S(70.0f), height - used - S(2.0f));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(2.0f), S(2.0f)));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.070f, 0.082f, 0.098f, 1.0f));
    ImGui::BeginChild("##texture_grid", ImVec2(0.0f, gridHeight), ImGuiChildFlags_None,
                      ImGuiWindowFlags_None);

    std::vector<const TextureAsset*> entries;
    entries.push_back(&textures_.bareTexture());
    for (const TextureAsset& texture : textures_.textures()) {
        if (textureSearch_[0] == '\0' || containsNoCase(texture.name, textureSearch_) ||
            containsNoCase(texture.key, textureSearch_)) {
            entries.push_back(&texture);
        }
    }

    const TextureAsset* activeTexture = textures_.findForFace(activeTextureName_);
    if (activeTexture == nullptr) {
        activeTexture = &textures_.bareTexture();
    }

    if (entries.empty()) {
        wrappedMuted("No textures match the search.");
    } else {
        const float spacing = S(6.0f);
        const float availableWidth = std::max(S(40.0f), ImGui::GetContentRegionAvail().x);
        const float minTile = S(66.0f);
        const int columns = std::max(
            1, static_cast<int>((availableWidth + spacing) / (minTile + spacing)));
        const float tileWidth =
            (availableWidth - spacing * static_cast<float>(columns - 1)) /
            static_cast<float>(columns);
        const float thumbnailHeight = std::max(S(30.0f), tileWidth - S(4.0f));
        const float labelHeight = S(21.0f);
        const float tileHeight = thumbnailHeight + labelHeight;

        for (size_t index = 0; index < entries.size(); ++index) {
            const TextureAsset& texture = *entries[index];
            const int column = static_cast<int>(index % static_cast<size_t>(columns));
            const int row = static_cast<int>(index / static_cast<size_t>(columns));
            ImGui::SetCursorPos(
                ImVec2(static_cast<float>(column) * (tileWidth + spacing),
                       static_cast<float>(row) * (tileHeight + spacing)));
            const ImVec2 tilePosition = ImGui::GetCursorScreenPos();

            ImGui::PushID(static_cast<int>(index));
            const bool pressed =
                ImGui::InvisibleButton("##texture_tile", ImVec2(tileWidth, tileHeight));
            const bool tileHovered = ImGui::IsItemHovered();
            ImGui::PopID();

            if (pressed) {
                setActiveTexture(texture.bare ? kUnassignedTexture : texture.name);
            }
            if (tileHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                setActiveTexture(texture.bare ? kUnassignedTexture : texture.name);
                applyActiveTexture(selectedFace_ < 0);
            }

            const bool isActive = activeTexture == &texture;
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            if (tileHovered && !isActive) {
                drawList->AddRectFilled(tilePosition,
                                        ImVec2(tilePosition.x + tileWidth,
                                               tilePosition.y + tileHeight),
                                        IM_COL32(255, 255, 255, 10), S(3.0f));
            }
            const ImVec2 imageMin(tilePosition.x + S(2.0f), tilePosition.y + S(2.0f));
            const ImVec2 imageMax(tilePosition.x + tileWidth - S(2.0f),
                                  tilePosition.y + thumbnailHeight);
            drawTexturePreview(drawList, texture, imageMin, imageMax, S(2.0f));
            drawList->AddRect(imageMin, imageMax, IM_COL32(66, 76, 90, 210), S(2.0f));

            if (isActive) {
                drawList->AddRect(tilePosition,
                                  ImVec2(tilePosition.x + tileWidth,
                                         tilePosition.y + tileHeight),
                                  theme::accentU32, S(3.0f), 0, S(2.0f));
            }

            ImFont* labelFont = isActive && theme::boldFont != nullptr ? theme::boldFont
                                                                      : ImGui::GetFont();
            const float labelSize = ImGui::GetFontSize() * 0.82f;
            const std::string label = texture.bare ? std::string("Bare") : texture.name;
            drawList->PushClipRect(
                ImVec2(tilePosition.x, imageMax.y),
                ImVec2(tilePosition.x + tileWidth, tilePosition.y + tileHeight), true);
            drawList->AddText(labelFont, labelSize,
                              ImVec2(tilePosition.x + S(3.0f), imageMax.y + S(2.0f)),
                              isActive ? theme::accentU32 : theme::textU32, label.c_str());
            drawList->PopClipRect();

            if (tileHovered) {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(
                    texture.bare ? "Bare / untextured" : texture.name.c_str());
                if (!texture.bare) {
                    ImGui::TextDisabled("%d x %d px", texture.width, texture.height);
                }
                if (!texture.builtin) {
                    const std::string path = pathToUtf8(texture.sourcePath);
                    ImGui::PushTextWrapPos(S(260.0f));
                    ImGui::TextDisabled("%s", path.c_str());
                    ImGui::PopTextWrapPos();
                }
                ImGui::Separator();
                ImGui::TextDisabled("Click to make active, double-click to apply.");
                ImGui::EndTooltip();
            }
        }

        const int usedRows =
            static_cast<int>((entries.size() + static_cast<size_t>(columns) - 1) /
                             static_cast<size_t>(columns));
        ImGui::SetCursorPos(
            ImVec2(0.0f, static_cast<float>(usedRows) * (tileHeight + spacing) + S(4.0f)));
        if (textures_.textures().empty()) {
            wrappedMuted("No imported textures yet. Use Import, Ctrl+I, or drop PNG files "
                         "onto the window.");
        } else if (entries.size() == 1 && textureSearch_[0] != '\0') {
            wrappedMuted("No textures match the search.");
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void App::drawPropertiesPanel(float height) {
    if (height < S(24.0f)) {
        return;
    }
    const float startY = ImGui::GetCursorScreenPos().y;
    Brush* brush = map_.brushById(selectedBrushId_);
    Patch* selectedPatch = map_.patchById(selectedPatchId_);
    Entity* selectedEntity = map_.entityById(selectedEntityId_);
    drawSectionHeader(brush != nullptr
                          ? "FACE / BRUSH"
                          : (selectedPatch != nullptr
                                 ? "PATCH"
                                 : (selectedEntity != nullptr ? "ENTITY" : "NO SELECTION")));

    const float used = ImGui::GetCursorScreenPos().y - startY;
    const float childHeight = std::max(S(40.0f), height - used);
    ImGui::BeginChild("##properties", ImVec2(0.0f, childHeight), ImGuiChildFlags_None,
                      ImGuiWindowFlags_None);

    if (brush == nullptr) {
        if (selectedPatch != nullptr) {
            ImGui::PushID(selectedPatch->id + 100000);
            const Entity* owner = map_.entityById(selectedPatch->entityId);
            ImGui::Text("Patch #%d", selectedPatch->id);
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)",
                                owner != nullptr ? owner->classname().c_str() : "worldspawn");
            if (selectedPatch->bounds.valid()) {
                const Vec3 center = selectedPatch->bounds.center();
                const Vec3 size = selectedPatch->bounds.size();
                ImGui::TextDisabled("Center %.0f, %.0f, %.0f", center.x, center.y, center.z);
                ImGui::TextDisabled("Size %.0f x %.0f x %.0f", size.x, size.y, size.z);
            }
            ImGui::TextDisabled("Control grid %d x %d  (%s)", selectedPatch->width,
                                selectedPatch->height,
                                selectedPatch->patchDef3 ? "patchDef3" : "patchDef2");
            ImGui::TextDisabled("Tessellation %d x %d  (%zu triangles)",
                                selectedPatch->tessCols, selectedPatch->tessRows,
                                selectedPatch->triangleIndices.size() / 3);

            const TextureAsset* shownTexture =
                textures_.findForFace(selectedPatch->texture);
            bool patchTextureMissing = false;
            if (shownTexture == nullptr) {
                patchTextureMissing = true;
                shownTexture = &textures_.missingTexture();
            }

            ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
            const ImVec2 previewMin = ImGui::GetCursorScreenPos();
            const float previewSize = S(44.0f);
            ImGui::Dummy(ImVec2(previewSize, previewSize));
            drawTexturePreview(ImGui::GetWindowDrawList(), *shownTexture, previewMin,
                               ImVec2(previewMin.x + previewSize, previewMin.y + previewSize),
                               S(3.0f));
            ImGui::GetWindowDrawList()->AddRect(
                previewMin, ImVec2(previewMin.x + previewSize, previewMin.y + previewSize),
                theme::borderU32, S(3.0f));
            ImGui::SameLine(0.0f, S(8.0f));
            ImGui::BeginGroup();
            ImGui::PushStyleColor(ImGuiCol_Text, theme::accent());
            ImGui::TextWrapped("%s", displayTextureName(selectedPatch->texture).c_str());
            ImGui::PopStyleColor();
            if (patchTextureMissing) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kErrorU32));
                ImGui::TextUnformatted("Missing in texture library");
                ImGui::PopStyleColor();
            } else {
                ImGui::TextDisabled("%d x %d px", shownTexture->width, shownTexture->height);
            }
            ImGui::EndGroup();

            ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
            if (accentButton("Apply Active Texture", ImVec2(-FLT_MIN, 0.0f))) {
                applyActiveTexture(false);
            }
            ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
            const float patchButtonWidth =
                (ImGui::GetContentRegionAvail().x - S(6.0f)) * 0.5f;
            if (ImGui::Button("Fit", ImVec2(patchButtonWidth, 0.0f))) {
                fitSelectedFaces(false);
            }
            ImGui::SameLine();
            if (ImGui::Button("Bare", ImVec2(patchButtonWidth, 0.0f))) {
                setSelectionBare(false);
            }
            ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
            if (ImGui::Button("Duplicate patch (Ctrl+D)", ImVec2(-FLT_MIN, 0.0f))) {
                duplicateSelectedBrush();
            }
            ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
            if (ImGui::Button("Frame selection (F)", ImVec2(-FLT_MIN, 0.0f))) {
                frameSelection();
            }
            ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
            if (ImGui::Button("Delete patch (Del)", ImVec2(-FLT_MIN, 0.0f))) {
                deleteSelection();
            }
            ImGui::PopID();
        } else if (selectedEntity != nullptr) {
            ImGui::PushID(selectedEntity->id);
            if (entityEditId_ != selectedEntity->id) {
                entityEditId_ = selectedEntity->id;
                std::snprintf(entityClassnameEdit_, sizeof(entityClassnameEdit_), "%s",
                              selectedEntity->classname().c_str());
                Vec3 origin;
                if (!parseEntityOrigin(*selectedEntity, origin)) {
                    origin = {};
                }
                entityOriginEdit_[0] = origin.x;
                entityOriginEdit_[1] = origin.y;
                entityOriginEdit_[2] = origin.z;
                newEntityPropertyKey_[0] = '\0';
                newEntityPropertyValue_[0] = '\0';
                entityEditHistoryPushed_ = false;
                entityOriginEditActive_ = false;
            } else if (!entityOriginEditActive_) {
                Vec3 origin;
                if (!parseEntityOrigin(*selectedEntity, origin)) {
                    origin = {};
                }
                entityOriginEdit_[0] = origin.x;
                entityOriginEdit_[1] = origin.y;
                entityOriginEdit_[2] = origin.z;
            }

            ImGui::Text("Entity #%d", selectedEntity->id);
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", isPointEntity(*selectedEntity)
                                             ? "point entity"
                                             : (map_.entityHasBrushes(selectedEntity->id) ||
                                                        map_.entityHasPatches(selectedEntity->id)
                                                    ? "brush entity"
                                                    : "entity"));
            ImGui::Dummy(ImVec2(0.0f, S(3.0f)));

            ImGui::TextDisabled("Class name");
            ImGui::SetNextItemWidth(-FLT_MIN);
            const bool classnameEdited =
                ImGui::InputText("##entity_classname", entityClassnameEdit_,
                                 sizeof(entityClassnameEdit_));
            if (ImGui::IsItemActivated()) {
                entityEditHistoryPushed_ = false;
            }
            const std::string editedClassName = trimCopy(entityClassnameEdit_);
            const bool classnameValid =
                isValidClassName(editedClassName) &&
                lowerCopy(editedClassName) != "worldspawn";
            if (classnameEdited && classnameValid) {
                if (!entityEditHistoryPushed_) {
                    beginEdit("Rename entity");
                    entityEditHistoryPushed_ = true;
                }
                selectedEntity->setProperty("classname", editedClassName);
                map_.modified = true;
            }
            if (ImGui::IsItemDeactivated()) {
                entityEditHistoryPushed_ = false;
            }
            if (!classnameValid) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kErrorU32));
                ImGui::TextWrapped("Enter a non-empty class name without spaces, quotes or braces "
                                   "(worldspawn is reserved).");
                ImGui::PopStyleColor();
            }

            ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
            ImGui::TextDisabled("Origin (X, Y, Z)");
            ImGui::SetNextItemWidth(-FLT_MIN);
            const bool originEdited =
                ImGui::InputFloat3("##entity_origin", entityOriginEdit_, "%.1f");
            if (ImGui::IsItemActivated()) {
                entityEditHistoryPushed_ = false;
                entityOriginEditActive_ = true;
            }
            if (originEdited) {
                const Vec3 origin{entityOriginEdit_[0], entityOriginEdit_[1],
                                  entityOriginEdit_[2]};
                if (isFinite(origin)) {
                    if (!entityEditHistoryPushed_) {
                        beginEdit("Move entity");
                        entityEditHistoryPushed_ = true;
                    }
                    setEntityOrigin(*selectedEntity, origin);
                    map_.modified = true;
                }
            }
            if (ImGui::IsItemDeactivated()) {
                entityEditHistoryPushed_ = false;
                entityOriginEditActive_ = false;
            }

            ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
            ImGui::TextDisabled("KEY / VALUE PROPERTIES");
            ImGui::Separator();
            int deletePropertyIndex = -1;
            if (ImGui::BeginTable("##entity_properties", 3,
                                  ImGuiTableFlags_SizingStretchProp |
                                      ImGuiTableFlags_NoSavedSettings)) {
                ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthStretch, 0.38f);
                ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.50f);
                ImGui::TableSetupColumn("##delete", ImGuiTableColumnFlags_WidthFixed,
                                        S(24.0f));
                for (int i = 0; i < static_cast<int>(selectedEntity->properties.size()); ++i) {
                    auto& property = selectedEntity->properties[static_cast<size_t>(i)];
                    ImGui::PushID(i);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    char keyBuffer[128];
                    std::snprintf(keyBuffer, sizeof(keyBuffer), "%s", property.first.c_str());
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::IsItemActivated()) {
                        entityEditHistoryPushed_ = false;
                    }
                    const bool keyEdited =
                        ImGui::InputText("##prop_key", keyBuffer, sizeof(keyBuffer));
                    if (ImGui::IsItemActivated()) {
                        entityEditHistoryPushed_ = false;
                    }
                    if (keyEdited) {
                        const std::string newKey = trimCopy(keyBuffer);
                        bool duplicate = false;
                        for (int j = 0;
                             j < static_cast<int>(selectedEntity->properties.size()); ++j) {
                            if (j != i &&
                                lowerCopy(selectedEntity->properties[static_cast<size_t>(j)]
                                              .first) == lowerCopy(newKey)) {
                                duplicate = true;
                                break;
                            }
                        }
                        if (isValidClassName(newKey) && !duplicate &&
                            newKey != property.first) {
                            if (!entityEditHistoryPushed_) {
                                beginEdit("Edit entity property");
                                entityEditHistoryPushed_ = true;
                            }
                            property.first = newKey;
                            map_.modified = true;
                            std::snprintf(entityClassnameEdit_, sizeof(entityClassnameEdit_),
                                          "%s", selectedEntity->classname().c_str());
                        }
                    }
                    if (ImGui::IsItemDeactivated()) {
                        entityEditHistoryPushed_ = false;
                    }

                    ImGui::TableNextColumn();
                    char valueBuffer[512];
                    std::snprintf(valueBuffer, sizeof(valueBuffer), "%s",
                                  property.second.c_str());
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    const bool valueEdited =
                        ImGui::InputText("##prop_value", valueBuffer, sizeof(valueBuffer));
                    if (ImGui::IsItemActivated()) {
                        entityEditHistoryPushed_ = false;
                    }
                    if (valueEdited) {
                        if (!entityEditHistoryPushed_) {
                            beginEdit("Edit entity property");
                            entityEditHistoryPushed_ = true;
                        }
                        property.second = valueBuffer;
                        map_.modified = true;
                        if (lowerCopy(property.first) == "classname") {
                            std::snprintf(entityClassnameEdit_, sizeof(entityClassnameEdit_),
                                          "%s", selectedEntity->classname().c_str());
                        } else if (lowerCopy(property.first) == "origin") {
                            Vec3 parsedOrigin;
                            if (parseEntityOrigin(*selectedEntity, parsedOrigin)) {
                                entityOriginEdit_[0] = parsedOrigin.x;
                                entityOriginEdit_[1] = parsedOrigin.y;
                                entityOriginEdit_[2] = parsedOrigin.z;
                            }
                        }
                    }
                    if (ImGui::IsItemDeactivated()) {
                        entityEditHistoryPushed_ = false;
                    }

                    ImGui::TableNextColumn();
                    const bool isClassname = lowerCopy(property.first) == "classname";
                    ImGui::BeginDisabled(isClassname);
                    if (ImGui::SmallButton("x")) {
                        deletePropertyIndex = i;
                    }
                    ImGui::EndDisabled();
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (deletePropertyIndex >= 0 &&
                deletePropertyIndex < static_cast<int>(selectedEntity->properties.size())) {
                beginEdit("Delete entity property");
                selectedEntity->properties.erase(selectedEntity->properties.begin() +
                                                 deletePropertyIndex);
                map_.modified = true;
                Vec3 parsedOrigin;
                if (!parseEntityOrigin(*selectedEntity, parsedOrigin)) {
                    parsedOrigin = {};
                }
                entityOriginEdit_[0] = parsedOrigin.x;
                entityOriginEdit_[1] = parsedOrigin.y;
                entityOriginEdit_[2] = parsedOrigin.z;
            }

            ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
            ImGui::TextDisabled("Add property");
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##new_prop_key", "key", newEntityPropertyKey_,
                                     sizeof(newEntityPropertyKey_));
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##new_prop_value", "value", newEntityPropertyValue_,
                                     sizeof(newEntityPropertyValue_));
            if (ImGui::Button("Add property", ImVec2(-FLT_MIN, 0.0f))) {
                const std::string key = trimCopy(newEntityPropertyKey_);
                if (!isValidClassName(key)) {
                    setStatus("Property key cannot be empty or contain spaces, quotes or braces.",
                              ToastKind::Error);
                } else {
                    beginEdit("Add entity property");
                    selectedEntity->setProperty(key, trimCopy(newEntityPropertyValue_));
                    map_.modified = true;
                    if (lowerCopy(key) == "classname") {
                        std::snprintf(entityClassnameEdit_, sizeof(entityClassnameEdit_), "%s",
                                      selectedEntity->classname().c_str());
                    }
                    newEntityPropertyKey_[0] = '\0';
                    newEntityPropertyValue_[0] = '\0';
                    entityEditHistoryPushed_ = false;
                    setStatus("Added property \"" + key + "\" to entity #" +
                                  std::to_string(selectedEntity->id) + ".",
                              ToastKind::Success);
                }
            }

            ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
            if (ImGui::Button("Frame selection (F)", ImVec2(-FLT_MIN, 0.0f))) {
                frameSelection();
            }
            ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
            if (ImGui::Button("Delete entity (Del)", ImVec2(-FLT_MIN, 0.0f))) {
                deleteSelection();
            }
            ImGui::PopID();
        } else {
            wrappedMuted("Select a brush, patch or an entity marker in the 3D view or in the Top "
                         "view to edit it.");
            ImGui::Dummy(ImVec2(0.0f, S(6.0f)));
            ImGui::SeparatorText("Quick workflow");
            ImGui::BulletText("Import a PNG texture (Ctrl+I).");
            ImGui::BulletText("Pick it in the texture browser.");
            ImGui::BulletText("Press B and drag a box in the Top view.");
            ImGui::BulletText("Click a brush face, then Apply.");
            ImGui::BulletText("Press Ctrl+E to spawn a point entity by class name.");
            ImGui::Dummy(ImVec2(0.0f, S(6.0f)));
            ImGui::TextDisabled("Tip: F frames the selection, Home frames the map.");
        }
    } else {
        ImGui::PushID(brush->id);
        const Entity* entity = map_.entityById(brush->entityId);
        const std::string entityName = entity != nullptr ? entity->classname() : "worldspawn";
        ImGui::Text("Brush #%d", brush->id);
        ImGui::SameLine();
        ImGui::TextDisabled("(%s)", entityName.c_str());
        const Vec3 center = brush->bounds.center();
        const Vec3 size = brush->bounds.size();
        ImGui::TextDisabled("Center %.0f, %.0f, %.0f", center.x, center.y, center.z);
        ImGui::TextDisabled("Size %.0f x %.0f x %.0f", size.x, size.y, size.z);

        const bool isWorldBrush = brush->entityId == map_.worldEntityId();
        if (isWorldBrush) {
            if (ImGui::Button("Make brush entity (func_wall)", ImVec2(-FLT_MIN, 0.0f))) {
                createBrushEntityFromSelection();
            }
            tooltipText("Creates a func_wall entity and assigns this brush to it");
        } else {
            if (ImGui::Button("Move brush to worldspawn", ImVec2(-FLT_MIN, 0.0f))) {
                moveSelectedBrushToWorld();
            }
            tooltipText("Assigns this brush back to worldspawn");
        }

        std::string faceCurrent = "All faces";
        if (selectedFace_ >= 0 && selectedFace_ < static_cast<int>(brush->faces.size())) {
            faceCurrent = "Face " + std::to_string(selectedFace_) + "  " +
                          faceSummary(brush->faces[selectedFace_]);
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##face_combo", faceCurrent.c_str())) {
            if (ImGui::Selectable("All faces", selectedFace_ < 0)) {
                selectedFace_ = -1;
            }
            for (size_t i = 0; i < brush->faces.size(); ++i) {
                const std::string label = "Face " + std::to_string(i) + "  " +
                                          faceSummary(brush->faces[i]);
                if (ImGui::Selectable(label.c_str(), selectedFace_ == static_cast<int>(i))) {
                    selectedFace_ = static_cast<int>(i);
                }
            }
            ImGui::EndCombo();
        }

        Face* face = nullptr;
        if (selectedFace_ >= 0 && selectedFace_ < static_cast<int>(brush->faces.size())) {
            face = &brush->faces[selectedFace_];
        }

        const TextureAsset* shownTexture = nullptr;
        bool faceTextureMissing = false;
        if (face != nullptr) {
            shownTexture = textures_.findForFace(face->texture);
            if (shownTexture == nullptr) {
                faceTextureMissing = true;
                shownTexture = &textures_.missingTexture();
            }
        } else {
            shownTexture = textures_.findForFace(activeTextureName_);
            if (shownTexture == nullptr) {
                shownTexture = &textures_.bareTexture();
            }
        }

        ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
        const ImVec2 previewMin = ImGui::GetCursorScreenPos();
        const float previewSize = S(44.0f);
        ImGui::Dummy(ImVec2(previewSize, previewSize));
        drawTexturePreview(ImGui::GetWindowDrawList(), *shownTexture, previewMin,
                           ImVec2(previewMin.x + previewSize, previewMin.y + previewSize),
                           S(3.0f));
        ImGui::GetWindowDrawList()->AddRect(
            previewMin, ImVec2(previewMin.x + previewSize, previewMin.y + previewSize),
            theme::borderU32, S(3.0f));
        ImGui::SameLine(0.0f, S(8.0f));
        ImGui::BeginGroup();
        std::string shownName;
        if (face != nullptr) {
            shownName = displayTextureName(face->texture);
        } else if (shownTexture->bare) {
            shownName = "Active: Bare";
        } else {
            shownName = "Active: " + shownTexture->name;
        }
        ImGui::PushStyleColor(ImGuiCol_Text, theme::accent());
        ImGui::TextWrapped("%s", shownName.c_str());
        ImGui::PopStyleColor();
        if (face != nullptr) {
            if (faceTextureMissing) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kErrorU32));
                ImGui::TextUnformatted("Missing in texture library");
                ImGui::PopStyleColor();
            } else {
                ImGui::TextDisabled("%d x %d px", shownTexture->width, shownTexture->height);
            }
        } else {
            ImGui::TextDisabled("%zu faces", brush->faces.size());
        }
        ImGui::EndGroup();

        ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
        if (accentButton("Apply Active Texture", ImVec2(-FLT_MIN, 0.0f))) {
            applyActiveTexture(selectedFace_ < 0);
        }
        tooltipText("Apply the active texture to the selected face, or to the whole brush "
                    "when All faces is selected (Ctrl+T).");

        ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
        const float buttonWidth = (ImGui::GetContentRegionAvail().x - S(12.0f)) / 3.0f;
        if (ImGui::Button("Fit", ImVec2(buttonWidth, 0.0f))) {
            fitSelectedFaces(selectedFace_ < 0);
        }
        tooltipText("Cover the selected face (or the brush) with its texture.");
        ImGui::SameLine();
        if (ImGui::Button("Reset UV", ImVec2(buttonWidth, 0.0f))) {
            beginEdit("Reset texture alignment");
            int resetCount = 0;
            if (selectedFace_ >= 0 &&
                selectedFace_ < static_cast<int>(brush->faces.size())) {
                resetTextureAlignment(brush->faces[selectedFace_]);
                ++resetCount;
            } else {
                for (Face& brushFace : brush->faces) {
                    resetTextureAlignment(brushFace);
                    ++resetCount;
                }
            }
            if (resetCount > 0) {
                map_.modified = true;
                setStatus("Reset texture alignment on " + std::to_string(resetCount) +
                              " face(s).");
            }
        }
        tooltipText("Reset UV axes, offsets, rotation and scale.");
        ImGui::SameLine();
        if (ImGui::Button("Bare", ImVec2(buttonWidth, 0.0f))) {
            setSelectionBare(selectedFace_ < 0);
        }
        tooltipText("Remove the texture from the face or the whole brush.");

        if (face != nullptr) {
            ImGui::Dummy(ImVec2(0.0f, S(3.0f)));
            ImGui::TextDisabled("UV MAPPING");
            ImGui::Separator();

            bool changed = false;
            if (ImGui::BeginTable("##uv_mapping", 2,
                                  ImGuiTableFlags_SizingStretchSame |
                                      ImGuiTableFlags_NoSavedSettings)) {
                auto dragField = [&](const char* label, const char* id, float* value,
                                     float speed, float minimum, float maximum,
                                     const char* format) {
                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", label);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    changed |= ImGui::DragFloat(id, value, speed, minimum, maximum, format);
                    if (ImGui::IsItemActivated()) {
                        beginEdit("Edit texture mapping");
                    }
                };

                ImGui::TableNextRow();
                dragField("Rotation", "##rotation", &face->rotation, 0.5f, -360.0f, 360.0f,
                          "%.1f deg");
                dragField("U scale", "##uscale", &face->uScale, 0.01f, -64.0f, 64.0f,
                          "%.3f");
                ImGui::TableNextRow();
                dragField("V scale", "##vscale", &face->vScale, 0.01f, -64.0f, 64.0f,
                          "%.3f");
                dragField("U offset", "##uoffset", &face->uOffset, 0.5f, -8192.0f, 8192.0f,
                          "%.1f");
                ImGui::TableNextRow();
                dragField("V offset", "##voffset", &face->vOffset, 0.5f, -8192.0f, 8192.0f,
                          "%.1f");
                ImGui::TableNextColumn();
                ImGui::TextDisabled("Face normal");
                ImGui::TextUnformatted(faceNormalLabel(*face).c_str());
                ImGui::EndTable();
            }
            if (changed) {
                map_.modified = true;
            }
        } else {
            wrappedMuted("Select a single face to edit rotation, scale and offsets.");
        }

        if (face != nullptr) {
            ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
            ImGui::TextDisabled("DISPLACEMENT");
            ImGui::Separator();
            if (!face->displacement.enabled) {
                ImGui::SetNextItemWidth(S(84.0f));
                ImGui::SliderInt("Power##disp_power", &displacementPower_, 1, 4);
                if (ImGui::Button("Create displacement", ImVec2(-FLT_MIN, 0.0f))) {
                    beginEdit("Create displacement");
                    makeFaceDisplacement(*face, displacementPower_);
                    rebuildBrush(*brush);
                    map_.modified = true;
                    setStatus("Created displacement on face " + std::to_string(selectedFace_) +
                                  " (power " + std::to_string(displacementPower_) + ").",
                              ToastKind::Success);
                }
                tooltipText("Tessellates the selected face with a Valve-style displacement grid");
            } else {
                ImGui::TextDisabled("Power %d  (%d x %d grid)  Elevation %.1f",
                                    face->displacement.power,
                                    face->displacement.gridSize(),
                                    face->displacement.gridSize(),
                                    face->displacement.elevation);
                const float halfWidth = (ImGui::GetContentRegionAvail().x - S(6.0f)) * 0.5f;
                if (ImGui::Button("Raise", ImVec2(halfWidth, 0.0f))) {
                    beginEdit("Offset displacement");
                    offsetFaceDisplacement(*face, std::max(snap_, 1.0f));
                    rebuildBrush(*brush);
                    map_.modified = true;
                }
                ImGui::SameLine();
                if (ImGui::Button("Lower", ImVec2(halfWidth, 0.0f))) {
                    beginEdit("Offset displacement");
                    offsetFaceDisplacement(*face, -std::max(snap_, 1.0f));
                    rebuildBrush(*brush);
                    map_.modified = true;
                }
                if (ImGui::Button("Scale x2", ImVec2(halfWidth, 0.0f))) {
                    beginEdit("Scale displacement");
                    scaleFaceDisplacement(*face, 2.0f);
                    rebuildBrush(*brush);
                    map_.modified = true;
                }
                ImGui::SameLine();
                if (ImGui::Button("Reset flat", ImVec2(halfWidth, 0.0f))) {
                    beginEdit("Reset displacement");
                    makeFaceDisplacement(*face, face->displacement.power);
                    rebuildBrush(*brush);
                    map_.modified = true;
                }
            }
            if (face->displacement.enabled) {
                if (ImGui::Button("Remove displacement", ImVec2(-FLT_MIN, 0.0f))) {
                    beginEdit("Remove displacement");
                    removeFaceDisplacement(*face);
                    rebuildBrush(*brush);
                    map_.modified = true;
                }
            }
        }

        ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
        if (ImGui::Button("Frame selection (F)", ImVec2(-FLT_MIN, 0.0f))) {
            frameSelection();
        }
        ImGui::PopID();
    }

    ImGui::EndChild();
}

void App::drawStatusBar(float y, float height, float width) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.082f, 0.096f, 0.114f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(10.0f), S(4.0f)));
    ImGui::Begin("##status_bar", nullptr,
                 kFixedWindowFlags | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);

    const ImU32 color = statusKind_ == ToastKind::Error
                            ? kStatusErrorU32
                            : (statusKind_ == ToastKind::Success ? kStatusSuccessU32
                                                                 : kStatusInfoU32);
    const ImVec2 dotPosition = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(S(10.0f), ImGui::GetTextLineHeight()));
    ImGui::GetWindowDrawList()->AddCircleFilled(
        ImVec2(dotPosition.x + S(3.0f),
               dotPosition.y + ImGui::GetTextLineHeight() * 0.5f),
        S(3.0f), color, 12);
    ImGui::SameLine(0.0f, S(2.0f));
    ImGui::TextUnformatted(statusText_.c_str());

    std::string rightText;
    if (cursorIn2D_ && !ImGui::GetIO().WantTextInput) {
        const Vec2 snapped = snapPoint(cursorWorld2D_);
        rightText = "X " + compactNumber(snapped.x) + "   Y " + compactNumber(snapped.y);
    } else if (const Brush* brush = map_.brushById(selectedBrushId_)) {
        rightText = "Brush #" + std::to_string(brush->id);
        if (selectedFace_ >= 0 && selectedFace_ < static_cast<int>(brush->faces.size())) {
            rightText += "   " + faceNormalLabel(brush->faces[selectedFace_]);
        }
    } else if (const Entity* entity = map_.entityById(selectedEntityId_)) {
        rightText = "Entity #" + std::to_string(entity->id) + "   " + entity->classname();
    } else {
        rightText = std::to_string(map_.brushes.size()) + " brushes";
    }
    rightText += "   |   " + std::to_string(textureCount()) + " textures";
    const float rightWidth = ImGui::CalcTextSize(rightText.c_str()).x;
    const float targetX = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x -
                          rightWidth;
    if (targetX > ImGui::GetCursorPosX() + S(12.0f)) {
        ImGui::SameLine();
        ImGui::SetCursorPosX(targetX);
        ImGui::PushStyleColor(ImGuiCol_Text, theme::textMutedU32);
        ImGui::TextUnformatted(rightText.c_str());
        ImGui::PopStyleColor();
    }

    const ImVec2 windowPosition = ImGui::GetWindowPos();
    ImGui::GetWindowDrawList()->AddLine(
        windowPosition, ImVec2(windowPosition.x + width, windowPosition.y),
        IM_COL32(48, 57, 69, 255), 1.0f);
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void App::drawSpawnEntityModal(const ImVec2& center) {
    if (spawnEntityPopupRequest_) {
        spawnEntityPopupRequest_ = false;
        spawnEntityError_.clear();
        ImGui::OpenPopup("Spawn Entity##pickaxe");
        spawnEntityPopupOpen_ = true;
        spawnEntityFocusPending_ = true;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Spawn Entity##pickaxe", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        if (theme::boldFont != nullptr) {
            ImGui::PushFont(theme::boldFont);
        }
        ImGui::TextUnformatted("Spawn point entity");
        if (theme::boldFont != nullptr) {
            ImGui::PopFont();
        }
        ImGui::TextDisabled("Type any class name manually, or pick a template below.");
        ImGui::Dummy(ImVec2(0.0f, S(3.0f)));

        ImGui::TextDisabled("Class name");
        if (spawnEntityFocusPending_) {
            ImGui::SetKeyboardFocusHere();
            spawnEntityFocusPending_ = false;
        }
        ImGui::SetNextItemWidth(S(360.0f));
        const bool submitted = ImGui::InputTextWithHint(
            "##spawn_classname", "e.g. info_player_start, light, monster_zombie",
            spawnClassName_, IM_ARRAYSIZE(spawnClassName_),
            ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::IsItemEdited()) {
            spawnEntityError_.clear();
        }
        tooltipText("The class name is written as-is to the entity's classname property.");

        ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
        ImGui::TextDisabled("Templates (HL1, Quake, HL2) - click to fill the field");
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, S(3.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.070f, 0.082f, 0.098f, 1.0f));
        ImGui::BeginChild("##entity_templates", ImVec2(S(470.0f), S(190.0f)),
                          ImGuiChildFlags_Borders);
        const auto& templates = entityTemplates();
        const std::string currentClassName = trimCopy(spawnClassName_);
        for (size_t i = 0; i < templates.size(); ++i) {
            const EntityTemplate& entry = templates[i];
            if (i == 0 || entry.group != templates[i - 1].group) {
                if (i != 0) {
                    ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
                }
                ImGui::PushStyleColor(ImGuiCol_Text, theme::accent());
                ImGui::TextUnformatted(std::string(entry.group).c_str());
                ImGui::PopStyleColor();
            }
            ImGui::PushID(static_cast<int>(i));
            const std::string className(entry.classname);
            const bool selected = currentClassName == className;
            if (ImGui::Selectable(className.c_str(), selected)) {
                std::snprintf(spawnClassName_, sizeof(spawnClassName_), "%s",
                              className.c_str());
                spawnEntityError_.clear();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s - %s", className.c_str(),
                                  std::string(entry.description).c_str());
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s", std::string(entry.description).c_str());
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();

        ImGui::Dummy(ImVec2(0.0f, S(3.0f)));
        ImGui::TextDisabled("Origin (X, Y, Z)");
        ImGui::SetNextItemWidth(S(300.0f));
        ImGui::InputFloat3("##spawn_origin", spawnOrigin_, "%.1f");
        ImGui::SameLine();
        if (ImGui::Button("Top view center")) {
            const Vec2 center2D = snapPoint(view2DCenter_);
            spawnOrigin_[0] = center2D.x;
            spawnOrigin_[1] = center2D.y;
            spawnOrigin_[2] = brushBaseZ_;
        }
        tooltipText("Reset the spawn position to the snapped Top view center and Base Z.");
        ImGui::Dummy(ImVec2(0.0f, S(3.0f)));

        if (!spawnEntityError_.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kErrorU32));
            ImGui::PushTextWrapPos(S(470.0f));
            ImGui::TextUnformatted(spawnEntityError_.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
            ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
        }

        if (accentButton("Spawn", ImVec2(S(100.0f), 0.0f)) || submitted) {
            if (spawnEntityFromDialog()) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(S(100.0f), 0.0f)) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            spawnEntityError_.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    } else if (spawnEntityPopupOpen_) {
        spawnEntityPopupOpen_ = false;
    }
}

void App::drawModals() {
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();

    if (requestUnsavedPopup_) {
        requestUnsavedPopup_ = false;
        pendingAction_ = pendingAction_ == PendingAction::None ? PendingAction::Quit
                                                              : pendingAction_;
        ImGui::OpenPopup("Unsaved changes##pickaxe");
        unsavedPopupOpen_ = true;
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Unsaved changes##pickaxe", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("This map has unsaved changes.");
        ImGui::TextDisabled("%s", map_.displayName().c_str());
        ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
        ImGui::TextWrapped("What would you like to do before continuing?");
        ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
        const float buttonWidth = S(104.0f);
        if (accentButton("Save", ImVec2(buttonWidth, 0.0f))) {
            if (saveDocument()) {
                const PendingAction action = pendingAction_;
                pendingAction_ = PendingAction::None;
                ImGui::CloseCurrentPopup();
                executeAction(action);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard", ImVec2(buttonWidth, 0.0f))) {
            const PendingAction action = pendingAction_;
            pendingAction_ = PendingAction::None;
            ImGui::CloseCurrentPopup();
            executeAction(action);
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(buttonWidth, 0.0f))) {
            pendingAction_ = PendingAction::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    } else if (unsavedPopupOpen_) {
        unsavedPopupOpen_ = false;
        pendingAction_ = PendingAction::None;
    }

    if (requestErrorPopup_) {
        requestErrorPopup_ = false;
        ImGui::OpenPopup("Error##pickaxe");
        errorPopupOpen_ = true;
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Error##pickaxe", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        if (theme::boldFont != nullptr) {
            ImGui::PushFont(theme::boldFont);
        }
        ImGui::TextUnformatted(errorTitle_.empty() ? "Something went wrong"
                                                   : errorTitle_.c_str());
        if (theme::boldFont != nullptr) {
            ImGui::PopFont();
        }
        ImGui::Dummy(ImVec2(0.0f, S(3.0f)));
        ImGui::PushTextWrapPos(S(560.0f));
        ImGui::TextUnformatted(errorMessage_.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
        if (errorTitle_.find("Texture") != std::string::npos) {
            if (ImGui::Button("Open textures folder", ImVec2(S(168.0f), 0.0f))) {
                showInExplorer(textures_.textureFolder());
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
        }
        if (accentButton("OK", ImVec2(S(84.0f), 0.0f))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    } else if (errorPopupOpen_) {
        errorPopupOpen_ = false;
    }

    drawSpawnEntityModal(center);

    if (showControlsPopupRequest_) {
        showControlsPopupRequest_ = false;
        ImGui::OpenPopup("Controls##pickaxe");
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Controls##pickaxe", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        if (theme::boldFont != nullptr) {
            ImGui::PushFont(theme::boldFont);
        }
        ImGui::TextUnformatted("Pickaxe controls");
        if (theme::boldFont != nullptr) {
            ImGui::PopFont();
        }
        ImGui::SeparatorText("File");
        ImGui::BulletText("Ctrl+N   New map");
        ImGui::BulletText("Ctrl+O   Open map");
        ImGui::BulletText("Ctrl+S   Save       Ctrl+Shift+S   Save as");
        ImGui::BulletText("Ctrl+I   Import textures");
        ImGui::BulletText("F12   Save a screenshot of the window");
        ImGui::SeparatorText("Editing");
        ImGui::BulletText("V   Select tool        B   Box tool");
        ImGui::BulletText("M   Move tool          R   Rotate tool");
        ImGui::BulletText("Ctrl+Z   Undo          Ctrl+Y / Ctrl+Shift+Z   Redo");
        ImGui::BulletText("Ctrl+T   Apply active texture");
        ImGui::BulletText("Ctrl+D   Duplicate brush, patch or entity");
        ImGui::BulletText("Ctrl+E   Spawn entity by class name");
        ImGui::BulletText("Del   Delete selected brush, patch or entity");
        ImGui::BulletText("Right panel: edit entity properties, brush entities and displacements");
        ImGui::BulletText("Esc   Cancel drag / deselect");
        ImGui::SeparatorText("Top view (2D)");
        ImGui::BulletText("Middle or right drag: pan     Alt+left drag: pan");
        ImGui::BulletText("Mouse wheel: zoom at cursor");
        ImGui::BulletText("Box tool: left drag to create a brush");
        ImGui::BulletText("Select or Move tool: left drag a brush, patch or entity on the grid");
        ImGui::BulletText("Rotate tool: drag around a brush to rotate it around Z (15 deg)");
        ImGui::SeparatorText("3D view");
        ImGui::BulletText("Right mouse: look around");
        ImGui::BulletText("W/A/S/D: fly     Q/E: down/up     Shift: faster");
        ImGui::BulletText("Mouse wheel: dolly     Left click: select a face or entity");
        ImGui::BulletText("Move tool: drag X/Y/Z arrows or the center XY handle");
        ImGui::BulletText("Rotate tool: drag an axis ring (15 deg, Shift = 1 deg)");
        ImGui::BulletText("F: frame selection     Home: frame all");
        ImGui::SeparatorText("Texture workflow");
        ImGui::BulletText("Import PNG files, pick a texture, then drag a box.");
        ImGui::BulletText("Click a face in 3D, then Apply or double-click a texture.");
        ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
        if (accentButton("Close", ImVec2(S(100.0f), 0.0f)) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (showAboutPopupRequest_) {
        showAboutPopupRequest_ = false;
        ImGui::OpenPopup("About Pickaxe##pickaxe");
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("About Pickaxe##pickaxe", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        if (theme::boldFont != nullptr) {
            ImGui::PushFont(theme::boldFont);
        }
        ImGui::TextUnformatted("Pickaxe 0.1");
        if (theme::boldFont != nullptr) {
            ImGui::PopFont();
        }
        ImGui::TextDisabled("A brush-first editor for Quake and GoldSource maps.");
        ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
        ImGui::TextUnformatted("Create boxes, apply textures, spawn entities and save Valve 220 .map files.");
        ImGui::TextDisabled("Textures: %s", TextureLibrary::supportedExtensionList().c_str());
        ImGui::TextDisabled("Built with Dear ImGui, stb_image, stb_image_write and OpenGL.");
        ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
        if (accentButton("Close", ImVec2(S(100.0f), 0.0f))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    (void)io;
}

} // namespace px
