#pragma once

#include "geometry.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace px {

constexpr const char* kUnassignedTexture = "__TB_empty";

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

    bool updatePlaneFromPoints();
    Vec2 textureCoord(const Vec3& point, int textureWidth, int textureHeight) const;
};

struct Brush {
    int id = 0;
    int entityId = 0;
    std::vector<Face> faces;
    AABB bounds;
    bool valid = false;
};

struct Entity {
    int id = 0;
    std::vector<std::pair<std::string, std::string>> properties;

    std::string classname() const;
    const std::string* findProperty(std::string_view key) const;
    void setProperty(std::string key, std::string value);
};

struct MapDocument {
    std::filesystem::path filePath;
    bool modified = false;
    std::string sourceFormat = "Valve 220";
    std::vector<Entity> entities;
    std::vector<Brush> brushes;
    int nextBrushId = 1;
    int nextEntityId = 1;

    void newDocument();
    Entity* worldEntity();
    const Entity* worldEntity() const;
    int worldEntityId();
    Entity* entityById(int id);
    const Entity* entityById(int id) const;
    Brush* brushById(int id);
    const Brush* brushById(int id) const;
    Brush& addBrush(Brush brush, int entityId = -1);
    Brush* duplicateBrush(int id, Vec3 offset);
    bool removeBrush(int id);
    bool entityHasBrushes(int entityId) const;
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
std::string faceNormalLabel(const Face& face);
bool parseEntityOrigin(const Entity& entity, Vec3& origin);
void setEntityOrigin(Entity& entity, const Vec3& origin);

// .map I/O -------------------------------------------------------------------
MapParseResult loadMapFile(const std::filesystem::path& path);
MapParseResult parseMapText(std::string_view text);
std::string saveMapToString(const MapDocument& document);
bool saveMapFile(const MapDocument& document, const std::filesystem::path& path,
                 std::string& error);
bool isPointInsideBrushFootprint(const Brush& brush, const Vec2& point);
std::vector<Vec2> brushFootprintHull(const Brush& brush);

} // namespace px
