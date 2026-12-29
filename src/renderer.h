#pragma once

#include "camera.h"
#include "map.h"
#include "texture.h"

namespace px {

struct ViewportRect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 1.0f;
    float height = 1.0f;
};

struct SceneRenderState {
    const MapDocument* document = nullptr;
    const TextureLibrary* textures = nullptr;
    Camera camera;
    ViewportRect rect;
    int selectedBrushId = 0;
    int selectedFace = -1;
    int hoveredBrushId = 0;
    int hoveredFace = -1;
    int selectedEntityId = 0;
    int hoveredEntityId = 0;
    int selectedPatchId = 0;
    int hoveredPatchId = 0;
    bool showGrid = true;
};

class Renderer {
public:
    void render(const SceneRenderState& state, float displayWidth, float displayHeight);

private:
    void drawBackground(const ViewportRect& rect);
    void drawGrid(const SceneRenderState& state);
    void drawBrushes(const SceneRenderState& state);
    void drawPatches(const SceneRenderState& state);
    void drawEntities(const SceneRenderState& state);
};

} // namespace px
