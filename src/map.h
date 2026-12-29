#pragma once

#include "geometry.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace px {

constexpr const char* kUnassignedTexture = "__TB_empty";

struct Face;

struct Displacement {
    bool enabled = false;
    int power = 2;
    Vec3 startPosition{0.0f, 0.0f, 0.0f};
    bool hasStartPosition = false;
    int flags = 0;
    float elevation = 0.0f;
    int subdiv = 0;
    // Row-major grids, gridSize() * gridSize(). Normals are unit vectors and
    // distances are offsets along the displacement normal in world units.
    std::vector<Vec3> normals;
    std::vector<float> distances;
    std::vector<float> alphas;
    std::vector<int> triangleTags;
    std::vector<std::pair<std::string, std::string>> extraRows;

    // Derived tessellation in face polygon corner order.
    std::vector<Vec3> gridPoints;
    std::vector<Vec2> gridUVs;
    std::vector<int> triangleIndices;
    AABB bounds;

    int gridSize() const { return (1 << (power < 1 ? 1 : (power > 4 ? 4 : power))) + 1; }
    void ensureGrids();
    void resetFlat(const Face& face);
    bool rebuild(const Face& face);
    void translate(const Vec3& offset);
    void rotate(const Vec3& center, const Vec3& axis, float angleRadians,
                const Vec3& previousNormal, const Vec3& newNormal);
    bool operator==(const Displacement& o) const {
        return enabled == o.enabled && power == o.power && startPosition == o.startPosition &&
               hasStartPosition == o.hasStartPosition && flags == o.flags &&
               elevation == o.elevation && subdiv == o.subdiv && normals == o.normals &&
               distances == o.distances && alphas == o.alphas &&
               triangleTags == o.triangleTags && extraRows == o.extraRows &&
               gridPoints == o.gridPoints && gridUVs == o.gridUVs &&
               triangleIndices == o.triangleIndices && bounds == o.bounds;
    }
};

struct Face {
    // Three points defining the map plane. The normal points towards the
    // outside of the brush: cross(p0 - p1, p2 - p1).
    Vec3 p0;
    Vec3 p1;
    Vec3 p2;
    Vec3 normal{0.0f, 0.0f, 1.0f};
    float dist = 0.0f;
    bool planeValid = false;

    std::string texture = kUnassignedTexture;

    // Valve 220 texture mapping.
    Vec3 uAxis{1.0f, 0.0f, 0.0f};
    Vec3 vAxis{0.0f, 1.0f, 0.0f};
    float uOffset = 0.0f;
    float vOffset = 0.0f;
    float rotation = 0.0f;
    float uScale = 1.0f;
    float vScale = 1.0f;

    // Clipped polygon, rebuilt from all brush planes.
    std::vector<Vec3> polygon;

    Displacement displacement;

    bool updatePlaneFromPoints();
    Vec2 textureCoord(const Vec3& point, int textureWidth, int textureHeight) const;
    bool hasDisplacement() const { return displacement.enabled; }
    bool operator==(const Face& o) const {
        return p0 == o.p0 && p1 == o.p1 && p2 == o.p2 && normal == o.normal &&
               dist == o.dist && planeValid == o.planeValid && texture == o.texture &&
               uAxis == o.uAxis && vAxis == o.vAxis && uOffset == o.uOffset &&
               vOffset == o.vOffset && rotation == o.rotation && uScale == o.uScale &&
               vScale == o.vScale && polygon == o.polygon && displacement == o.displacement;
    }
};

struct Brush {
    int id = 0;
    int entityId = 0;
    std::vector<Face> faces;
    AABB bounds;
    bool valid = false;
    bool operator==(const Brush& o) const {
        return id == o.id && entityId == o.entityId && faces == o.faces &&
               bounds == o.bounds && valid == o.valid;
    }
};

struct PatchControlPoint {
    Vec3 position;
    float u = 0.0f;
    float v = 0.0f;
    bool operator==(const PatchControlPoint& o) const {
        return position == o.position && u == o.u && v == o.v;
    }
};

struct Patch {
    int id = 0;
    int entityId = 0;
    std::string texture = kUnassignedTexture;
    int width = 3;
    int height = 3;
    bool patchDef3 = false;
    int subdivX = 0;
    int subdivY = 0;
    std::vector<std::vector<PatchControlPoint>> points;

    // Derived Bezier tessellation.
    int tessCols = 0;
    int tessRows = 0;
    std::vector<Vec3> vertices;
    std::vector<Vec2> uvs;
    std::vector<int> triangleIndices;
    AABB bounds;
    bool valid = false;
    bool operator==(const Patch& o) const {
        return id == o.id && entityId == o.entityId && texture == o.texture &&
               width == o.width && height == o.height && patchDef3 == o.patchDef3 &&
               subdivX == o.subdivX && subdivY == o.subdivY && points == o.points &&
               tessCols == o.tessCols && tessRows == o.tessRows && vertices == o.vertices &&
               uvs == o.uvs && triangleIndices == o.triangleIndices && bounds == o.bounds &&
               valid == o.valid;
    }
};

struct Entity {
    int id = 0;
    std::vector<std::pair<std::string, std::string>> properties;

    std::string classname() const;
    const std::string* findProperty(std::string_view key) const;
    void setProperty(std::string key, std::string value);
    bool operator==(const Entity& o) const {
        return id == o.id && properties == o.properties;
    }
};

struct MapDocument {
    std::filesystem::path filePath;
    bool modified = false;
    std::string sourceFormat = "Valve 220";
    std::vector<Entity> entities;
    std::vector<Brush> brushes;
    std::vector<Patch> patches;
    int nextBrushId = 1;
    int nextPatchId = 1;
    int nextEntityId = 1;

    void newDocument();
    Entity* worldEntity();
    const Entity* worldEntity() const;
    int worldEntityId();
    Entity* entityById(int id);
    const Entity* entityById(int id) const;
    Brush* brushById(int id);
    const Brush* brushById(int id) const;
    Patch* patchById(int id);
    const Patch* patchById(int id) const;
    Brush& addBrush(Brush brush, int entityId = -1);
    Brush* duplicateBrush(int id, Vec3 offset);
    bool removeBrush(int id);
    Patch& addPatch(Patch patch, int entityId = -1);
    Patch* duplicatePatch(int id, Vec3 offset);
    bool removePatch(int id);
    bool entityHasBrushes(int entityId) const;
    bool entityHasPatches(int entityId) const;
    AABB entityBounds(int entityId) const;
    Entity& addEntity(Entity entity);
    bool removeEntity(int id);

    std::string displayName() const;
};

struct MapParseResult {
    MapDocument document;
    bool ok = false;
    std::string error;
};

// Geometry helpers -----------------------------------------------------------
bool rebuildBrush(Brush& brush);
Face makeFaceFromPoints(const Vec3& p0, const Vec3& p1, const Vec3& p2,
                        std::string texture = kUnassignedTexture);
void setDefaultTextureAxes(Face& face);
void resetTextureAlignment(Face& face);
void fitTextureToFace(Face& face, int textureWidth, int textureHeight);
void offsetTextureToBrushCenter(Face& face, const Vec3& center);
Brush makeBoxBrush(const Vec3& minimum, const Vec3& maximum, int entityId,
                   const std::string& texture);
void translateBrush(Brush& brush, const Vec3& offset);
void rotateBrush(Brush& brush, const Vec3& center, const Vec3& axis, float degrees);
void translatePatch(Patch& patch, const Vec3& offset);
void rotatePatch(Patch& patch, const Vec3& center, const Vec3& axis, float degrees);
bool rebuildPatch(Patch& patch);
void makeFaceDisplacement(Face& face, int power);
void removeFaceDisplacement(Face& face);
void offsetFaceDisplacement(Face& face, float delta);
void scaleFaceDisplacement(Face& face, float scale);
void fitPatchTexture(Patch& patch, int textureWidth, int textureHeight);
std::string faceNormalLabel(const Face& face);
bool parseEntityOrigin(const Entity& entity, Vec3& origin);
void setEntityOrigin(Entity& entity, const Vec3& origin);
bool entityPivot(const MapDocument& document, const Entity& entity, Vec3& out);
void translateEntity(MapDocument& document, int entityId, const Vec3& offset);
void rotateEntity(MapDocument& document, int entityId, const Vec3& center, const Vec3& axis,
                  float degrees);

// .map I/O -------------------------------------------------------------------
MapParseResult loadMapFile(const std::filesystem::path& path);
MapParseResult parseMapText(std::string_view text);
std::string saveMapToString(const MapDocument& document);
bool saveMapFile(const MapDocument& document, const std::filesystem::path& path,
                 std::string& error);
bool isPointInsideBrushFootprint(const Brush& brush, const Vec2& point);
std::vector<Vec2> brushFootprintHull(const Brush& brush);

} // namespace px
