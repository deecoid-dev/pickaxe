#include "renderer.h"

#include "theme.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <GL/gl.h>

#include <algorithm>
#include <cmath>

namespace px {
namespace {

float lightForNormal(const Vec3& normal) {
    const Vec3 lightDirection = normalize(Vec3{0.35f, 0.62f, 0.80f});
    const float diffuse = std::max(0.0f, dot(normal, lightDirection));
    return 0.66f + diffuse * 0.34f;
}

void drawFaceTriangles(const Face& face, int textureWidth, int textureHeight, float brightness) {
    if (face.polygon.size() < 3) {
        return;
    }
    const std::vector<int> indices = triangulatePolygon(face.polygon, face.normal);
    if (indices.size() < 3) {
        return;
    }
    glColor3f(brightness, brightness, brightness);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        for (int k = 0; k < 3; ++k) {
            const int index = indices[i + static_cast<size_t>(k)];
            if (index < 0 || index >= static_cast<int>(face.polygon.size())) {
                continue;
            }
            const Vec3& vertex = face.polygon[static_cast<size_t>(index)];
            const Vec2 uv = face.textureCoord(vertex, textureWidth, textureHeight);
            glTexCoord2f(uv.x, uv.y);
            glVertex3f(vertex.x, vertex.y, vertex.z);
        }
    }
    glEnd();
}

bool hasDisplacementSurface(const Face& face) {
    return face.displacement.enabled && face.displacement.triangleIndices.size() >= 3 &&
           face.displacement.gridPoints.size() >= 3;
}

void drawDisplacementTriangles(const Face& face, int textureWidth, int textureHeight,
                               float brightness) {
    const Displacement& disp = face.displacement;
    if (!hasDisplacementSurface(face)) {
        return;
    }
    const float width = static_cast<float>(std::max(textureWidth, 1));
    const float height = static_cast<float>(std::max(textureHeight, 1));
    const bool useGridUv = disp.gridUVs.size() == disp.gridPoints.size();
    glColor3f(brightness, brightness, brightness);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i + 2 < disp.triangleIndices.size(); i += 3) {
        for (int k = 0; k < 3; ++k) {
            const int index = disp.triangleIndices[i + static_cast<size_t>(k)];
            if (index < 0 || index >= static_cast<int>(disp.gridPoints.size())) {
                continue;
            }
            const Vec3& vertex = disp.gridPoints[static_cast<size_t>(index)];
            Vec2 uv;
            if (useGridUv) {
                uv = {disp.gridUVs[static_cast<size_t>(index)].x / width,
                      disp.gridUVs[static_cast<size_t>(index)].y / height};
            } else {
                uv = face.textureCoord(vertex, textureWidth, textureHeight);
            }
            glTexCoord2f(uv.x, uv.y);
            glVertex3f(vertex.x, vertex.y, vertex.z);
        }
    }
    glEnd();
}

void drawDisplacementWireframe(const Displacement& disp, float r, float g, float b, float a,
                               float width) {
    const int size = disp.gridSize();
    if (disp.gridPoints.size() < static_cast<size_t>(size * size) || size < 2) {
        return;
    }
    glColor4f(r, g, b, a);
    glLineWidth(width);
    for (int row = 0; row < size; ++row) {
        glBegin(GL_LINE_STRIP);
        for (int col = 0; col < size; ++col) {
            const Vec3& point = disp.gridPoints[static_cast<size_t>(row * size + col)];
            glVertex3f(point.x, point.y, point.z);
        }
        glEnd();
    }
    for (int col = 0; col < size; ++col) {
        glBegin(GL_LINE_STRIP);
        for (int row = 0; row < size; ++row) {
            const Vec3& point = disp.gridPoints[static_cast<size_t>(row * size + col)];
            glVertex3f(point.x, point.y, point.z);
        }
        glEnd();
    }
}

void drawPatchWireframe(const Patch& patch, float r, float g, float b, float a, float width) {
    if (patch.tessCols < 2 || patch.tessRows < 2 ||
        patch.vertices.size() <
            static_cast<size_t>(patch.tessCols * patch.tessRows)) {
        return;
    }
    glColor4f(r, g, b, a);
    glLineWidth(width);
    for (int row = 0; row < patch.tessRows; ++row) {
        glBegin(GL_LINE_STRIP);
        for (int col = 0; col < patch.tessCols; ++col) {
            const Vec3& point =
                patch.vertices[static_cast<size_t>(row * patch.tessCols + col)];
            glVertex3f(point.x, point.y, point.z);
        }
        glEnd();
    }
    for (int col = 0; col < patch.tessCols; ++col) {
        glBegin(GL_LINE_STRIP);
        for (int row = 0; row < patch.tessRows; ++row) {
            const Vec3& point =
                patch.vertices[static_cast<size_t>(row * patch.tessCols + col)];
            glVertex3f(point.x, point.y, point.z);
        }
        glEnd();
    }
}

void drawPolygonOutline(const std::vector<Vec3>& polygon, float r, float g, float b, float a,
                        float width) {
    if (polygon.size() < 3) {
        return;
    }
    glColor4f(r, g, b, a);
    glLineWidth(width);
    glBegin(GL_LINE_LOOP);
    for (const Vec3& vertex : polygon) {
        glVertex3f(vertex.x, vertex.y, vertex.z);
    }
    glEnd();
}

float chooseGridStep(const Camera& camera) {
    const float height = std::max(std::fabs(camera.position.z), 1.0f);
    float distance = std::max(height, length(Vec3{camera.position.x, camera.position.y, 0.0f}) *
                                             0.06f);
    float step = 64.0f;
    while (distance > 4200.0f) {
        step *= 2.0f;
        distance *= 0.5f;
    }
    while (distance < 600.0f && step > 16.0f) {
        step *= 0.5f;
        distance *= 2.0f;
    }
    return step;
}

} // namespace

void Renderer::render(const SceneRenderState& state, float displayWidth, float displayHeight) {
    if (state.document == nullptr || state.textures == nullptr || state.rect.width < 2.0f ||
        state.rect.height < 2.0f) {
        return;
    }
    const ViewportRect& rect = state.rect;
    const int px = static_cast<int>(std::round(rect.x));
    const int pw = std::max(1, static_cast<int>(std::round(rect.width)));
    const int ph = std::max(1, static_cast<int>(std::round(rect.height)));
    const int py = std::max(0, static_cast<int>(std::round(displayHeight - rect.y - rect.height)));

    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();

    glEnable(GL_SCISSOR_TEST);
    glScissor(px, py, pw, ph);
    glViewport(px, py, pw, ph);

    drawBackground(rect);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);

    const float aspect = rect.width / std::max(rect.height, 1.0f);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(state.camera.projectionMatrix(aspect).m);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(state.camera.viewMatrix().m);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_COLOR_MATERIAL);
    glShadeModel(GL_FLAT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);

    if (state.showGrid) {
        drawGrid(state);
    }
    drawBrushes(state);
    drawPatches(state);
    drawEntities(state);

    glDisable(GL_SCISSOR_TEST);
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}

void Renderer::drawBackground(const ViewportRect& rect) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, 1.0, 0.0, 1.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    const ImVec4 top = ImGui::ColorConvertU32ToFloat4(theme::viewportTopU32);
    const ImVec4 bottom = ImGui::ColorConvertU32ToFloat4(theme::viewportBottomU32);
    const ImVec4 horizon(0.095f, 0.115f, 0.14f, 1.0f);
    glBegin(GL_QUADS);
    glColor4f(top.x, top.y, top.z, 1.0f);
    glVertex2f(0.0f, 1.0f);
    glVertex2f(1.0f, 1.0f);
    glColor4f(horizon.x, horizon.y, horizon.z, 1.0f);
    glVertex2f(1.0f, 0.45f);
    glVertex2f(0.0f, 0.45f);

    glColor4f(horizon.x, horizon.y, horizon.z, 1.0f);
    glVertex2f(0.0f, 0.45f);
    glVertex2f(1.0f, 0.45f);
    glColor4f(bottom.x, bottom.y, bottom.z, 1.0f);
    glVertex2f(1.0f, 0.0f);
    glVertex2f(0.0f, 0.0f);
    glEnd();
    (void)rect;
}

void Renderer::drawGrid(const SceneRenderState& state) {
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);

    const float step = chooseGridStep(state.camera);
    const int lineCount = 64;
    const float halfExtent = step * static_cast<float>(lineCount);
    const float centerX =
        std::floor(state.camera.position.x / step + 0.5f) * step;
    const float centerY =
        std::floor(state.camera.position.y / step + 0.5f) * step;
    const float minX = centerX - halfExtent;
    const float maxX = centerX + halfExtent;
    const float minY = centerY - halfExtent;
    const float maxY = centerY + halfExtent;

    glLineWidth(1.0f);
    glBegin(GL_LINES);
    glColor4f(0.45f, 0.52f, 0.61f, 0.12f);
    for (int i = -lineCount; i <= lineCount; ++i) {
        if ((i % 8) == 0) {
            continue;
        }
        const float x = centerX + static_cast<float>(i) * step;
        const float y = centerY + static_cast<float>(i) * step;
        glVertex3f(x, minY, 0.0f);
        glVertex3f(x, maxY, 0.0f);
        glVertex3f(minX, y, 0.0f);
        glVertex3f(maxX, y, 0.0f);
    }
    glEnd();

    glBegin(GL_LINES);
    glColor4f(0.55f, 0.63f, 0.73f, 0.24f);
    for (int i = -lineCount; i <= lineCount; i += 8) {
        const float x = centerX + static_cast<float>(i) * step;
        const float y = centerY + static_cast<float>(i) * step;
        glVertex3f(x, minY, 0.0f);
        glVertex3f(x, maxY, 0.0f);
        glVertex3f(minX, y, 0.0f);
        glVertex3f(maxX, y, 0.0f);
    }
    glEnd();

    // World axes are useful for orientation while the grid itself follows the
    // camera and therefore remains effectively infinite.
    glLineWidth(1.5f);
    glBegin(GL_LINES);
    const float axisLength = step * 6.0f;
    glColor4f(0.90f, 0.32f, 0.28f, 0.60f);
    glVertex3f(-axisLength, 0.0f, 0.02f);
    glVertex3f(axisLength, 0.0f, 0.02f);
    glColor4f(0.38f, 0.82f, 0.43f, 0.58f);
    glVertex3f(0.0f, -axisLength, 0.02f);
    glVertex3f(0.0f, axisLength, 0.02f);
    glEnd();

    glDepthMask(GL_TRUE);
}

void Renderer::drawBrushes(const SceneRenderState& state) {
    const MapDocument& document = *state.document;
    const TextureLibrary& textures = *state.textures;

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.08f);
    glCullFace(GL_BACK);

    for (const Brush& brush : document.brushes) {
        for (const Face& face : brush.faces) {
            if (face.polygon.size() < 3 &&
                !(face.displacement.enabled && hasDisplacementSurface(face))) {
                continue;
            }
            const TextureAsset& texture = textures.resolve(face.texture);
            glBindTexture(GL_TEXTURE_2D, texture.glTexture);
            const float brightness = lightForNormal(face.normal);
            if (hasDisplacementSurface(face)) {
                drawDisplacementTriangles(face, texture.width, texture.height, brightness);
            } else {
                drawFaceTriangles(face, texture.width, texture.height, brightness);
            }
        }
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_ALPHA_TEST);

    // Subtle edge pass.
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glLineWidth(1.0f);
    for (const Brush& brush : document.brushes) {
        for (const Face& face : brush.faces) {
            if (hasDisplacementSurface(face)) {
                drawDisplacementWireframe(face.displacement, 0.02f, 0.025f, 0.03f, 0.36f,
                                          0.8f);
                continue;
            }
            if (face.polygon.size() < 3) {
                continue;
            }
            glColor4f(0.02f, 0.025f, 0.03f, 0.46f);
            glBegin(GL_LINE_LOOP);
            for (const Vec3& vertex : face.polygon) {
                glVertex3f(vertex.x, vertex.y, vertex.z);
            }
            glEnd();
        }
    }

    // Selection highlights are drawn on top of the scene so they remain easy
    // to find even on busy maps.
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    const Brush* selectedBrush = document.brushById(state.selectedBrushId);
    if (selectedBrush != nullptr) {
        for (size_t i = 0; i < selectedBrush->faces.size(); ++i) {
            const Face& face = selectedBrush->faces[i];
            if (hasDisplacementSurface(face)) {
                const bool selected = static_cast<int>(i) == state.selectedFace;
                drawDisplacementWireframe(face.displacement, 1.0f, 0.62f, 0.24f,
                                          selected ? 1.0f : 0.55f,
                                          selected ? 2.5f : 1.2f);
                continue;
            }
            if (face.polygon.size() < 3) {
                continue;
            }
            if (static_cast<int>(i) == state.selectedFace) {
                drawPolygonOutline(face.polygon, 1.0f, 0.62f, 0.24f, 1.0f, 2.5f);
            } else {
                drawPolygonOutline(face.polygon, 1.0f, 0.60f, 0.22f, 0.42f, 1.2f);
            }
        }
    }

    auto drawEntityBrushOutline = [&](int entityId, float r, float g, float b, float a,
                                      float width) {
        if (entityId == 0) {
            return;
        }
        for (const Brush& brush : document.brushes) {
            if (brush.entityId != entityId) {
                continue;
            }
            for (const Face& face : brush.faces) {
                if (hasDisplacementSurface(face)) {
                    drawDisplacementWireframe(face.displacement, r, g, b, a, width);
                } else if (face.polygon.size() >= 3) {
                    drawPolygonOutline(face.polygon, r, g, b, a, width);
                }
            }
        }
        for (const Patch& patch : document.patches) {
            if (patch.entityId == entityId && patch.valid) {
                drawPatchWireframe(patch, r, g, b, a, width);
            }
        }
    };
    drawEntityBrushOutline(state.selectedEntityId, 1.0f, 0.62f, 0.24f, 0.85f, 2.0f);
    drawEntityBrushOutline(state.hoveredEntityId, 1.0f, 0.86f, 0.65f, 0.6f, 1.5f);

    if (state.hoveredBrushId != 0 &&
        (state.hoveredBrushId != state.selectedBrushId || state.hoveredFace != state.selectedFace)) {
        if (const Brush* hoverBrush = document.brushById(state.hoveredBrushId)) {
            if (state.hoveredFace >= 0 &&
                state.hoveredFace < static_cast<int>(hoverBrush->faces.size())) {
                const Face& hoverFace = hoverBrush->faces[state.hoveredFace];
                if (hasDisplacementSurface(hoverFace)) {
                    drawDisplacementWireframe(hoverFace.displacement, 1.0f, 0.86f, 0.65f, 0.85f,
                                              1.75f);
                } else {
                    drawPolygonOutline(hoverFace.polygon, 1.0f, 0.86f, 0.65f, 0.75f, 1.75f);
                }
            }
        }
    }

    // Translucent face overlay.
    if (selectedBrush != nullptr && state.selectedFace >= 0 &&
        state.selectedFace < static_cast<int>(selectedBrush->faces.size())) {
        const Face& face = selectedBrush->faces[state.selectedFace];
        const bool displacement = hasDisplacementSurface(face);
        if (face.polygon.size() >= 3 || displacement) {
            glEnable(GL_DEPTH_TEST);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(-1.0f, -1.0f);
            glColor4f(1.0f, 0.62f, 0.24f, 0.28f);
            glBegin(GL_TRIANGLES);
            if (displacement) {
                const Displacement& disp = face.displacement;
                for (size_t i = 0; i + 2 < disp.triangleIndices.size(); i += 3) {
                    for (int k = 0; k < 3; ++k) {
                        const int index = disp.triangleIndices[i + static_cast<size_t>(k)];
                        if (index >= 0 &&
                            index < static_cast<int>(disp.gridPoints.size())) {
                            const Vec3& vertex = disp.gridPoints[static_cast<size_t>(index)];
                            glVertex3f(vertex.x, vertex.y, vertex.z);
                        }
                    }
                }
            } else {
                const std::vector<int> indices =
                    triangulatePolygon(face.polygon, face.normal);
                for (int index : indices) {
                    if (index >= 0 && index < static_cast<int>(face.polygon.size())) {
                        const Vec3& vertex = face.polygon[static_cast<size_t>(index)];
                        glVertex3f(vertex.x, vertex.y, vertex.z);
                    }
                }
            }
            glEnd();
            glDisable(GL_POLYGON_OFFSET_FILL);
            glDisable(GL_DEPTH_TEST);
        }
    }

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glLineWidth(1.0f);
}

void Renderer::drawPatches(const SceneRenderState& state) {
    const MapDocument& document = *state.document;
    const TextureLibrary& textures = *state.textures;
    if (document.patches.empty()) {
        return;
    }

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.08f);
    glCullFace(GL_BACK);

    for (const Patch& patch : document.patches) {
        if (!patch.valid || patch.vertices.size() < 3 || patch.triangleIndices.size() < 3) {
            continue;
        }
        const TextureAsset& texture = textures.resolve(patch.texture);
        glBindTexture(GL_TEXTURE_2D, texture.glTexture);
        const float width = static_cast<float>(std::max(texture.width, 1));
        const float height = static_cast<float>(std::max(texture.height, 1));
        Vec3 normal{0.0f, 0.0f, 1.0f};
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
            const Vec3 computed = cross(
                patch.vertices[static_cast<size_t>(ib)] -
                    patch.vertices[static_cast<size_t>(ia)],
                patch.vertices[static_cast<size_t>(ic)] -
                    patch.vertices[static_cast<size_t>(ia)]);
            if (lengthSquared(computed) > 1e-6f) {
                normal = normalize(computed);
                break;
            }
        }
        const float brightness = lightForNormal(normal);
        glColor3f(brightness, brightness, brightness);
        glBegin(GL_TRIANGLES);
        for (size_t i = 0; i + 2 < patch.triangleIndices.size(); i += 3) {
            for (int k = 0; k < 3; ++k) {
                const int index = patch.triangleIndices[i + static_cast<size_t>(k)];
                if (index < 0 || index >= static_cast<int>(patch.vertices.size())) {
                    continue;
                }
                const size_t vertexIndex = static_cast<size_t>(index);
                Vec2 uv{0.0f, 0.0f};
                if (vertexIndex < patch.uvs.size()) {
                    uv = {patch.uvs[vertexIndex].x / width, patch.uvs[vertexIndex].y / height};
                }
                const Vec3& vertex = patch.vertices[vertexIndex];
                glTexCoord2f(uv.x, uv.y);
                glVertex3f(vertex.x, vertex.y, vertex.z);
            }
        }
        glEnd();
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_ALPHA_TEST);

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    for (const Patch& patch : document.patches) {
        if (patch.valid) {
            drawPatchWireframe(patch, 0.02f, 0.025f, 0.03f, 0.40f, 0.8f);
        }
    }

    glDisable(GL_DEPTH_TEST);
    for (const Patch& patch : document.patches) {
        if (!patch.valid) {
            continue;
        }
        if (patch.id == state.selectedPatchId) {
            drawPatchWireframe(patch, 1.0f, 0.62f, 0.24f, 1.0f, 2.5f);
            glEnable(GL_DEPTH_TEST);
            glEnable(GL_BLEND);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(-1.0f, -1.0f);
            glColor4f(1.0f, 0.62f, 0.24f, 0.22f);
            glBegin(GL_TRIANGLES);
            for (int index : patch.triangleIndices) {
                if (index >= 0 && index < static_cast<int>(patch.vertices.size())) {
                    const Vec3& vertex = patch.vertices[static_cast<size_t>(index)];
                    glVertex3f(vertex.x, vertex.y, vertex.z);
                }
            }
            glEnd();
            glDisable(GL_POLYGON_OFFSET_FILL);
            glDisable(GL_DEPTH_TEST);
        } else if (patch.id == state.hoveredPatchId) {
            drawPatchWireframe(patch, 1.0f, 0.86f, 0.65f, 0.85f, 1.75f);
        }
    }

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glLineWidth(1.0f);
}

void Renderer::drawEntities(const SceneRenderState& state) {
    const MapDocument& document = *state.document;
    const Entity* world = document.worldEntity();

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    auto drawMarker = [&](const Entity& entity) {
        if (&entity == world) {
            return;
        }
        Vec3 origin;
        if (!entityPivot(document, entity, origin)) {
            return;
        }
        const bool selected = entity.id == state.selectedEntityId;
        const bool hovered = entity.id == state.hoveredEntityId;

        float r = 0.36f;
        float g = 0.74f;
        float b = 0.98f;
        float a = 0.72f;
        if (hovered) {
            r = 0.72f;
            g = 0.90f;
            b = 1.0f;
            a = 0.95f;
        }
        if (selected) {
            r = 1.0f;
            g = 0.62f;
            b = 0.24f;
            a = 1.0f;
        }

        if (std::fabs(origin.z) > 0.5f) {
            glLineWidth(1.0f);
            glColor4f(r, g, b, 0.22f);
            glBegin(GL_LINES);
            glVertex3f(origin.x, origin.y, origin.z);
            glVertex3f(origin.x, origin.y, 0.0f);
            glEnd();
        }

        // Keep point-entity markers a constant, readable size on screen.
        const float depth =
            std::max(dot(origin - state.camera.position, state.camera.forward()), 0.01f);
        const float worldPerPixel =
            2.0f * std::tan(state.camera.fovY * 0.5f * 3.14159265358979323846f / 180.0f) *
            depth / std::max(state.rect.height, 1.0f);
        const float screenRadius =
            (selected ? 7.0f : (hovered ? 5.8f : 4.5f)) * std::max(theme::uiScale, 0.5f);
        const float size = screenRadius * worldPerPixel;
        const Vec3 vertices[6] = {
            {origin.x + size, origin.y, origin.z},
            {origin.x - size, origin.y, origin.z},
            {origin.x, origin.y + size, origin.z},
            {origin.x, origin.y - size, origin.z},
            {origin.x, origin.y, origin.z + size},
            {origin.x, origin.y, origin.z - size},
        };
        static constexpr int kEdges[12][2] = {
            {0, 2}, {0, 3}, {0, 4}, {0, 5}, {1, 2}, {1, 3},
            {1, 4}, {1, 5}, {2, 4}, {2, 5}, {3, 4}, {3, 5},
        };
        glLineWidth(selected ? 2.4f : (hovered ? 1.8f : 1.3f));
        glColor4f(r, g, b, a);
        glBegin(GL_LINES);
        for (const auto& edge : kEdges) {
            const Vec3& first = vertices[edge[0]];
            const Vec3& second = vertices[edge[1]];
            glVertex3f(first.x, first.y, first.z);
            glVertex3f(second.x, second.y, second.z);
        }
        glEnd();
    };

    for (const Entity& entity : document.entities) {
        if (entity.id != state.selectedEntityId && entity.id != state.hoveredEntityId) {
            drawMarker(entity);
        }
    }
    for (const Entity& entity : document.entities) {
        if (entity.id == state.selectedEntityId || entity.id == state.hoveredEntityId) {
            drawMarker(entity);
        }
    }

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glLineWidth(1.0f);
}

} // namespace px
