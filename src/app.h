#pragma once

#include "camera.h"
#include "map.h"
#include "renderer.h"
#include "texture.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct ImVec2;
struct ImDrawList;

namespace px {

struct ViewportRect;

class App {
public:
    App();
    ~App();

    bool initialize(void* windowHandle, const std::filesystem::path& executableDirectory,
                    const std::string& initialMapPath, std::string& error);
    void shutdown();

    // Builds the Dear ImGui frame. Call between ImGui::NewFrame() and
    // ImGui::Render().
    void frame();

    // Draws the OpenGL scene. Call after ImGui::Render() and before the ImGui
    // backend render call.
    void renderScene();

    bool wantsQuit() const { return wantsQuit_; }
    void requestClose();
    void queueDroppedFiles(const std::vector<std::filesystem::path>& files);
    std::wstring windowTitle() const;

    // Screenshot capture is performed by the window layer after the frame has
    // been rendered into the OpenGL back buffer, but before SwapBuffers.
    bool screenshotReady() const { return screenshotReady_; }
    const std::filesystem::path& screenshotPath() const { return screenshotPath_; }
    void finishScreenshot(bool saved, const std::string& error);

private:
    enum class Tool { Select, Box, Move, Rotate };
    enum class PendingAction { None, NewMap, OpenMap, Quit };
    enum class ToastKind { Info, Success, Error };

    struct FaceHit {
        bool hit = false;
        int brushId = 0;
        int faceIndex = -1;
        int patchId = 0;
        float distance = 0.0f;
        Vec3 position;
    };

    template <typename T>
    struct HistoryItemChange {
        int beforeIndex = -1;
        int afterIndex = -1;
        bool hasBefore = false;
        bool hasAfter = false;
        T before;
        T after;
    };

    struct DocumentDelta {
        std::vector<HistoryItemChange<Entity>> entities;
        std::vector<HistoryItemChange<Brush>> brushes;
        std::vector<HistoryItemChange<Patch>> patches;
        int beforeNextBrushId = 0;
        int afterNextBrushId = 0;
        int beforeNextPatchId = 0;
        int afterNextPatchId = 0;
        int beforeNextEntityId = 0;
        int afterNextEntityId = 0;
        bool beforeStateValid = false;
        bool afterStateValid = false;
        std::string beforeSourceFormat;
        std::string afterSourceFormat;
    };

    struct HistoryEntry {
        std::shared_ptr<DocumentDelta> delta;
        bool forward = false;
        bool pending = false;
        int selectedBrushId = 0;
        int selectedFace = -1;
        int selectedEntityId = 0;
        int selectedPatchId = 0;
        std::string label;
    };

    // Layout and frame helpers
    void updateSelectionValidity();
    void handleGlobalShortcuts(bool modalOpen);
    void drawMainMenu(float& menuHeight);
    void drawToolbar(float top, float height, float windowWidth);
    void drawLeftPanel(float x, float y, float width, float height);
    void drawRightPanel(float x, float y, float width, float height);
    void drawViewport(float x, float y, float width, float height);
    void interact2D(const ViewportRect& rect, bool hovered);
    void draw2D(const ViewportRect& rect, bool hovered);
    void interact3D(const ViewportRect& rect, bool hovered);
    void draw3DOverlay(const ViewportRect& rect, bool hovered);
    void drawStatusBar(float y, float height, float windowWidth);
    void drawModals();
    void drawSpawnEntityModal(const ImVec2& center);
    void drawTextureBrowser(float height);
    void drawPropertiesPanel(float height);

    // Editing
    void createBoxFromFields();
    void createBox(const Vec3& minimum, const Vec3& maximum);
    void createPatchFromFields();
    void duplicateSelectedBrush();
    void deleteSelectedBrush();
    void deleteSelection();
    void openSpawnEntityDialog();
    bool spawnEntityFromDialog();
    void selectEntity(int entityId);
    void selectPatch(int patchId);
    bool isPointEntity(const Entity& entity) const;
    bool entityOriginForDisplay(const Entity& entity, Vec3& origin) const;
    void applyActiveTexture(bool allFaces);
    void setSelectionBare(bool allFaces);
    void fitSelectedFaces(bool allFaces);
    void setActiveTexture(const std::string& name);
    void selectBrush(int brushId, int faceIndex);
    void clearSelection();
    void validateSelectedFace();
    void createBrushEntityFromSelection();
    void moveSelectedBrushToWorld();

    // Undo / redo
    void beginEdit(const std::string& label);
    void finalizePendingEdit();
    void discardPendingEdit();
    void undo();
    void redo();
    bool canUndo() const { return !undoStack_.empty(); }
    bool canRedo() const { return !redoStack_.empty(); }
    void resetHistory();
    void refreshModifiedFlag();
    DocumentDelta computeDocumentDelta(const MapDocument& before,
                                       const MapDocument& after) const;
    void applyDocumentDelta(MapDocument& document, const DocumentDelta& delta,
                            bool forward) const;
    void captureSelection(HistoryEntry& entry) const;
    void restoreSelection(const HistoryEntry& entry);

    // 2D / 3D transform gizmos
    bool projectWorldToScreen(const Vec3& point, const ViewportRect& rect,
                              ImVec2& screen) const;
    Ray mouseRay(const ViewportRect& rect, const ImVec2& mouse) const;
    void updateTransformHover(const ViewportRect& rect, const ImVec2& mouse);
    bool beginTransformDrag(const ViewportRect& rect, const ImVec2& mouse);
    void updateTransformDrag(const ViewportRect& rect, const ImVec2& mouse);
    void finishTransformDrag(bool cancel);
    void drawTransformGizmo(ImDrawList* drawList, const ViewportRect& rect);
    bool cancelActiveTransforms();
    float gizmoWorldSize(const Vec3& center) const;

    // File operations
    void requestAction(PendingAction action);
    void executeAction(PendingAction action);
    void newMap();
    bool openMapPath(const std::filesystem::path& path);
    void openMapWithDialog();
    bool saveDocument();
    bool saveDocumentAs();
    void importTexturesWithDialog();
    void importTexturePaths(const std::vector<std::filesystem::path>& files);
    void processDroppedFiles();

    // Views and selection
    AABB mapBounds() const;
    AABB selectionBounds() const;
    void frameAll(bool resetOrientation);
    void frameSelection();
    void fitTopView(const AABB& bounds);
    FaceHit pickFace(const ViewportRect& rect, const ImVec2& mouse) const;
    int pickBrush2D(const Vec2& worldPoint) const;
    int pickPatch2D(const Vec2& worldPoint) const;
    int pickEntity2D(const Vec2& worldPoint) const;
    int pickEntity3D(const ViewportRect& rect, const ImVec2& mouse, float maxDistance) const;
    bool selectedTransformCenter(Vec3& center) const;
    bool selectionCanRotate() const;
    void transformSelectionByDelta(const Vec3& delta);
    void rotateSelectionByAngle(const Vec3& center, const Vec3& axis, float snapped);
    ImVec2 worldTo2D(const Vec2& point, const ViewportRect& rect) const;
    Vec2 screenTo2D(const ImVec2& screen, const ViewportRect& rect) const;
    Vec2 snapPoint(const Vec2& point) const;
    int textureCount() const;

    // Screenshots
    void requestScreenshot();
    std::filesystem::path makeScreenshotPath() const;
    std::filesystem::path screenshotsFolder() const;

    // Notifications
    void setStatus(const std::string& text, ToastKind kind = ToastKind::Info);
    void showError(const std::string& title, const std::string& message);
    void updateWindowStatusFromMap();

    // Dialog/native window access
    void* windowHandle_ = nullptr;
    std::filesystem::path executableDirectory_;

    MapDocument map_;
    TextureLibrary textures_;
    Renderer renderer_;
    Camera camera_;

    std::vector<HistoryEntry> undoStack_;
    std::vector<HistoryEntry> redoStack_;
    std::optional<MapDocument> activeEditBefore_;
    std::string savedMapText_;
    bool savedStateValid_ = false;

    int selectedBrushId_ = 0;
    int selectedFace_ = -1;
    int selectedEntityId_ = 0;
    int selectedPatchId_ = 0;
    int hoveredBrushId_ = 0;
    int hoveredFace_ = -1;
    int hoveredBrush2D_ = 0;
    int hoveredEntityId_ = 0;
    int hoveredEntity2D_ = 0;
    int hoveredPatchId_ = 0;
    int hoveredPatch2D_ = 0;

    Tool tool_ = Tool::Select;
    float snap_ = 16.0f;
    float brushWidth_ = 128.0f;
    float brushDepth_ = 128.0f;
    float brushHeight_ = 128.0f;
    float brushBaseZ_ = 0.0f;
    bool autoFitTextures_ = true;

    std::string activeTextureName_ = kUnassignedTexture;
    char textureSearch_[128] = {};

    bool showGrid_ = true;
    bool showControlsPopupRequest_ = false;
    bool showAboutPopupRequest_ = false;

    // Viewport split
    ViewportRect rect2D_;
    ViewportRect rect3D_;
    float viewportSplit_ = 0.49f;
    bool splitterActive_ = false;

    // 2D view
    Vec2 view2DCenter_{0.0f, 0.0f};
    float view2DZoom_ = 0.32f;
    bool panning2D_ = false;
    bool boxDragActive_ = false;
    Vec2 boxDragStart_;
    Vec2 boxDragCurrent_;
    bool moveActive_ = false;
    bool movePatch_ = false;
    bool moveEntity_ = false;
    int moveEntityId_ = 0;
    Vec2 moveStartSnapped_;
    Vec2 moveDelta_;
    Brush moveOriginal_;
    Patch movePatchOriginal_;
    MapDocument moveEntityOriginal_;
    bool moveHistoryPushed_ = false;
    bool cursorIn2D_ = false;
    Vec2 cursorWorld2D_;
    bool cursorIn3D_ = false;

    // 2D rotation around the Z axis.
    bool rotate2DActive_ = false;
    bool rotate2DPatch_ = false;
    Brush rotate2DOriginal_;
    Patch rotate2DOriginalPatch_;
    Vec3 rotate2DCenter_;
    float rotate2DLastAngle_ = 0.0f;
    float rotate2DRawAngle_ = 0.0f;
    float rotate2DAngle_ = 0.0f;
    bool rotate2DHistoryPushed_ = false;

    // 3D transform gizmo.
    enum class TransformTarget { None, Brush, Patch, Entity };
    int hoveredGizmoAxis_ = -1; // 0=X, 1=Y, 2=Z, 3=XY center handle
    bool transformDragActive_ = false;
    bool transformRotating_ = false;
    int transformAxis_ = -1;
    TransformTarget transformTarget_ = TransformTarget::None;
    int transformTargetId_ = 0;
    Brush transformOriginal_;
    Patch transformOriginalPatch_;
    MapDocument transformEntityOriginal_;
    Vec3 transformCenter_;
    Vec3 transformStartPoint_;
    float transformStartParameter_ = 0.0f;
    float transformRawAngle_ = 0.0f;
    float transformAngle_ = 0.0f;
    float transformLastAngle_ = 0.0f;
    Vec3 transformMoveDelta_;
    float transformGizmoSize_ = 32.0f;
    bool transformHistoryPushed_ = false;
    bool transformMoved_ = false;

    // 3D view
    bool looking3D_ = false;
    float flySpeed_ = 720.0f;

    // Status line
    std::string statusText_ = "Ready";
    ToastKind statusKind_ = ToastKind::Info;

    // Screenshot scheduling. A short delay lets the UI settle on the final
    // layout before the back buffer is read.
    std::filesystem::path screenshotPath_;
    bool screenshotPending_ = false;
    bool screenshotReady_ = false;
    float screenshotDelay_ = 0.0f;
    
    // Modal / dialog state
    PendingAction pendingAction_ = PendingAction::None;
    bool requestUnsavedPopup_ = false;
    bool unsavedPopupOpen_ = false;
    bool requestErrorPopup_ = false;
    bool errorPopupOpen_ = false;
    std::string errorTitle_;
    std::string errorMessage_;
    std::string lastSaveError_;

    // Entity spawning and editing
    bool spawnEntityPopupRequest_ = false;
    bool spawnEntityPopupOpen_ = false;
    bool spawnEntityFocusPending_ = false;
    char spawnClassName_[128] = {};
    float spawnOrigin_[3] = {0.0f, 0.0f, 0.0f};
    std::string spawnEntityError_;
    int entityEditId_ = 0;
    char entityClassnameEdit_[128] = {};
    float entityOriginEdit_[3] = {0.0f, 0.0f, 0.0f};
    bool entityEditHistoryPushed_ = false;
    bool entityOriginEditActive_ = false;
    char newEntityPropertyKey_[128] = {};
    char newEntityPropertyValue_[256] = {};
    int displacementPower_ = 2;
    bool patchEditHistoryPushed_ = false;

    std::vector<std::filesystem::path> pendingDroppedFiles_;
    bool wantsQuit_ = false;
    bool firstFrame_ = true;

    std::string startupError_;
};

} // namespace px
