#include "map.h"

#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>

using namespace px;

namespace {

int g_failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::printf("FAIL: %s\n", message);
        ++g_failures;
    }
}

std::string fmt(float v) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.6g", static_cast<double>(v));
    return buffer;
}

std::string point(const Vec3& p) {
    return "( " + fmt(p.x) + " " + fmt(p.y) + " " + fmt(p.z) + " )";
}

void testBoxAndRoundTrip() {
    Brush box = makeBoxBrush({0, 0, 0}, {128, 64, 32}, 1, "brick01");
    check(box.faces.size() == 6, "box has six faces");
    check(box.valid, "box geometry is valid");
    check(box.bounds.minimum.x == 0.0f && box.bounds.maximum.x == 128.0f, "box X bounds");
    check(box.bounds.minimum.z == 0.0f && box.bounds.maximum.z == 32.0f, "box Z bounds");
    for (const Face& face : box.faces) {
        check(face.polygon.size() == 4, "box face is a quad");
        check(face.planeValid, "box face plane is valid");
    }

    MapDocument document;
    document.newDocument();
    document.addBrush(box, document.worldEntityId());
    check(document.brushes.size() == 1, "document has one brush");

    const std::string text = saveMapToString(document);
    check(text.find("Valve 220") != std::string::npos, "Valve format header is present");
    check(text.find("brick01") != std::string::npos, "texture name survives save");
    check(text.find("worldspawn") != std::string::npos, "worldspawn is written");

    MapParseResult loaded = parseMapText(text);
    check(loaded.ok, "saved map parses again");
    if (loaded.ok) {
        check(loaded.document.entities.size() == 1, "roundtrip entity count");
        check(loaded.document.brushes.size() == 1, "roundtrip brush count");
        if (loaded.document.brushes.size() == 1) {
            const Brush& loadedBrush = loaded.document.brushes.front();
            check(loadedBrush.valid, "roundtrip brush is valid");
            check(loadedBrush.faces.size() == 6, "roundtrip face count");
            check(loadedBrush.faces.front().texture == "brick01", "roundtrip texture");
            check(loadedBrush.bounds.maximum.y == 64.0f, "roundtrip bounds");
        }
    }
}

void testEntitySpawnAndRoundTrip() {
    MapDocument document;
    document.newDocument();
    const int worldId = document.worldEntityId();

    Entity spawn;
    spawn.setProperty("classname", "info_player_start");
    setEntityOrigin(spawn, Vec3{16.0f, -32.0f, 40.0f});
    Entity& added = document.addEntity(std::move(spawn));
    const int spawnId = added.id;
    check(spawnId != worldId, "spawned entity gets a new id");
    check(document.entities.size() == 2, "document has a spawned entity");
    check(!document.entityHasBrushes(spawnId), "spawned point entity has no brushes");

    Vec3 origin;
    const Entity* stored = document.entityById(spawnId);
    check(stored != nullptr, "spawned entity can be found by id");
    check(stored != nullptr && parseEntityOrigin(*stored, origin),
          "spawned entity has a parseable origin");
    check(std::fabs(origin.x - 16.0f) < 0.001f && std::fabs(origin.y + 32.0f) < 0.001f &&
              std::fabs(origin.z - 40.0f) < 0.001f,
          "spawned entity origin matches");

    const std::string text = saveMapToString(document);
    check(text.find("\"classname\" \"info_player_start\"") != std::string::npos,
          "spawned classname is written");
    check(text.find("\"origin\" \"16 -32 40\"") != std::string::npos,
          "spawned origin is written");

    MapParseResult loaded = parseMapText(text);
    check(loaded.ok, "map with spawned entity parses again");
    if (loaded.ok) {
        check(loaded.document.entities.size() == 2, "roundtrip entity count with spawn");
        bool found = false;
        for (const Entity& entity : loaded.document.entities) {
            Vec3 loadedOrigin;
            if (entity.classname() == "info_player_start" &&
                parseEntityOrigin(entity, loadedOrigin) &&
                std::fabs(loadedOrigin.x - 16.0f) < 0.001f &&
                std::fabs(loadedOrigin.y + 32.0f) < 0.001f &&
                std::fabs(loadedOrigin.z - 40.0f) < 0.001f) {
                found = true;
            }
        }
        check(found, "roundtrip preserves spawned classname and origin");
    }

    Brush attached = makeBoxBrush({0.0f, 0.0f, 0.0f}, {32.0f, 32.0f, 32.0f}, 1, "stone");
    document.addBrush(std::move(attached), spawnId);
    check(document.entityHasBrushes(spawnId), "entityHasBrushes detects attached brushes");
    check(!document.removeEntity(worldId), "worldspawn cannot be removed");
    check(document.removeEntity(spawnId), "spawned entity can be removed");
    check(document.entities.size() == 1, "removing a spawned entity updates entity count");
    check(document.brushes.empty(), "removing an entity also removes its brushes");

    Entity broken;
    broken.setProperty("classname", "light");
    broken.setProperty("origin", "1 2");
    check(!parseEntityOrigin(broken, origin), "malformed origin is rejected");
}

void testStandardQuakeInput() {
    Brush box = makeBoxBrush({-64, -32, 0}, {64, 32, 64}, 1, "stone");
    check(box.valid, "standard test box is valid");

    std::ostringstream map;
    map << "{\n\"classname\" \"worldspawn\"\n{\n";
    for (const Face& face : box.faces) {
        map << point(face.p0) << " " << point(face.p1) << " " << point(face.p2)
            << " stone 0 0 0 1 1\n";
    }
    map << "}\n}\n";
    map << "{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n";

    MapParseResult parsed = parseMapText(map.str());
    if (!parsed.ok) {
        std::printf("  standard map error: %s\n", parsed.error.c_str());
    }
    check(parsed.ok, "standard Quake map parses");
    if (parsed.ok) {
        check(parsed.document.brushes.size() == 1, "standard map brush count");
        check(parsed.document.entities.size() == 2, "standard map entity count");
        check(parsed.document.sourceFormat.find("Quake") != std::string::npos,
              "standard map format detected");
        if (!parsed.document.brushes.empty()) {
            check(parsed.document.brushes.front().faces.size() == 6,
                  "standard map face count");
            check(parsed.document.brushes.front().valid, "standard map brush valid");
        }
    }
}

void testValveAxesRoundTrip() {
    Brush box = makeBoxBrush({0, 0, 0}, {64, 64, 64}, 1, "unused");
    check(box.valid, "Valve test box is valid");

    std::ostringstream text;
    text << "{\n\"classname\" \"worldspawn\"\n\"mapversion\" \"220\"\n{\n";
    for (size_t i = 0; i < box.faces.size(); ++i) {
        const Face& face = box.faces[i];
        text << point(face.p0) << " " << point(face.p1) << " " << point(face.p2) << " ";
        if (i == 0) {
            text << "floor_tex [ 1 0 0 8 ] [ 0 -1 0 4 ] 90 2 4\n";
        } else {
            text << "wall_tex [ " << fmt(face.uAxis.x) << " " << fmt(face.uAxis.y) << " "
                 << fmt(face.uAxis.z) << " 0 ] [ " << fmt(face.vAxis.x) << " "
                 << fmt(face.vAxis.y) << " " << fmt(face.vAxis.z) << " 0 ] 0 1 1\n";
        }
    }
    text << "}\n}\n";

    MapParseResult parsed = parseMapText(text.str());
    check(parsed.ok, "Valve axes map parses");
    if (parsed.ok) {
        check(parsed.document.brushes.size() == 1, "Valve brush count");
        if (!parsed.document.brushes.empty()) {
            const Brush& brush = parsed.document.brushes.front();
            check(brush.faces.size() == 6, "Valve face count");
            check(!brush.faces.empty() && brush.faces[0].texture == "floor_tex",
                  "Valve texture name");
            check(!brush.faces.empty() && brush.faces[0].rotation == 90.0f,
                  "Valve rotation preserved");
            check(!brush.faces.empty() && brush.faces[0].uScale == 2.0f,
                  "Valve U scale preserved");
            check(brush.bounds.valid(), "Valve brush has bounds");
            check(brush.valid, "Valve brush is valid");
        }
    }
}

void testBadMap() {
    MapParseResult parsed = parseMapText("{\n\"classname\" \"worldspawn\"\n{\nnot a side\n}\n}\n");
    check(!parsed.ok, "malformed map is rejected");
    check(!parsed.error.empty(), "malformed map has an error");
}

void testRayPick() {
    Brush box = makeBoxBrush({-32, -32, -32}, {32, 32, 32}, 1, "test");
    check(box.valid, "pick box is valid");
    Ray ray{{0.0f, 0.0f, 200.0f}, {0.0f, 0.0f, -1.0f}};
    bool hit = false;
    float closest = 1e30f;
    for (const Face& face : box.faces) {
        if (face.polygon.size() < 3) {
            continue;
        }
        for (size_t i = 1; i + 1 < face.polygon.size(); ++i) {
            float distance = 0.0f;
            if (intersectRayTriangle(ray, face.polygon[0], face.polygon[i], face.polygon[i + 1],
                                     distance) &&
                distance < closest) {
                closest = distance;
                hit = true;
            }
        }
    }
    check(hit, "ray hits box");
    check(std::fabs(closest - 168.0f) < 0.1f, "ray hits top plane");
}

void testRotateBrush() {
    Brush box = makeBoxBrush({0, 0, 0}, {128, 64, 32}, 1, "brick01");
    check(box.valid, "rotate test box is valid");
    if (box.faces.size() < 3 || box.faces[2].polygon.empty()) {
        check(false, "rotate test face polygon exists");
        return;
    }

    Face& face = box.faces[2];
    face.uScale = 2.0f;
    face.vScale = 3.0f;
    face.uOffset = 8.0f;
    face.vOffset = -4.0f;
    face.rotation = 10.0f;

    const Vec3 center = box.bounds.center();
    const Vec3 sample = face.polygon[0];
    const Vec2 before = face.textureCoord(sample, 64, 64);

    rotateBrush(box, center, {0.0f, 0.0f, 1.0f}, 90.0f);
    check(box.valid, "rotated box is valid");
    check(box.faces.size() == 6, "rotated box keeps six faces");

    const Vec3 rotatedSample(center.x - (sample.y - center.y),
                             center.y + (sample.x - center.x), sample.z);
    const Vec2 after = box.faces[2].textureCoord(rotatedSample, 64, 64);
    check(std::fabs(after.x - before.x) < 0.0005f &&
              std::fabs(after.y - before.y) < 0.0005f,
          "rotation keeps texture coordinates anchored to the brush");

    const Vec3 size = box.bounds.size();
    check(std::fabs(size.x - 64.0f) < 0.01f && std::fabs(size.y - 128.0f) < 0.01f &&
              std::fabs(size.z - 32.0f) < 0.01f,
          "rotation swaps the footprint dimensions");
    check(length(box.bounds.center() - center) < 0.01f,
          "rotation keeps the brush centered");

    rotateBrush(box, center, {0.0f, 0.0f, 1.0f}, -90.0f);
    const Vec3 returned = box.bounds.size();
    check(std::fabs(returned.x - 128.0f) < 0.01f &&
              std::fabs(returned.y - 64.0f) < 0.01f,
          "reverse rotation restores the footprint");
}

bool nearly(float a, float b, float epsilon = 0.01f) {
    return std::fabs(a - b) <= epsilon;
}

void testConcavePolygonTriangulation() {
    const std::vector<Vec3> lShape = {
        {0.0f, 0.0f, 0.0f}, {4.0f, 0.0f, 0.0f}, {4.0f, 1.0f, 0.0f},
        {1.0f, 1.0f, 0.0f}, {1.0f, 4.0f, 0.0f}, {0.0f, 4.0f, 0.0f},
    };
    const std::vector<int> indices = triangulatePolygon(lShape, Vec3{0.0f, 0.0f, 1.0f});
    check(indices.size() == 12, "concave L polygon triangulates into 4 triangles");
    float area = 0.0f;
    bool coversInside = false;
    bool coversNotch = false;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const int ia = indices[i];
        const int ib = indices[i + 1];
        const int ic = indices[i + 2];
        if (ia < 0 || ib < 0 || ic < 0 || ia >= 6 || ib >= 6 || ic >= 6) {
            check(false, "concave triangulation indices are in range");
            continue;
        }
        const Vec3& a = lShape[static_cast<size_t>(ia)];
        const Vec3& b = lShape[static_cast<size_t>(ib)];
        const Vec3& c = lShape[static_cast<size_t>(ic)];
        area += std::fabs(cross(b - a, c - a).z) * 0.5f;
        if (pointInTriangle2D(Vec2{0.5f, 0.5f}, Vec2{a.x, a.y}, Vec2{b.x, b.y},
                              Vec2{c.x, c.y})) {
            coversInside = true;
        }
        if (pointInTriangle2D(Vec2{3.0f, 3.0f}, Vec2{a.x, a.y}, Vec2{b.x, b.y},
                              Vec2{c.x, c.y})) {
            coversNotch = true;
        }
    }
    check(nearly(area, 7.0f, 0.001f), "concave triangulation preserves polygon area");
    check(coversInside, "concave triangulation covers the solid corner");
    check(!coversNotch, "concave triangulation leaves the notch empty");

    check(pointInTriangle2D(Vec2{1.0f, 1.0f}, Vec2{0.0f, 0.0f}, Vec2{4.0f, 0.0f},
                            Vec2{0.0f, 4.0f}),
          "point in triangle works on a CCW triangle");
    check(pointInTriangle2D(Vec2{1.0f, 1.0f}, Vec2{0.0f, 0.0f}, Vec2{0.0f, 4.0f},
                            Vec2{4.0f, 0.0f}),
          "point in triangle works on a CW triangle");
}

void testInvalidBrushStillRenderable() {
    Brush box = makeBoxBrush({0.0f, 0.0f, 0.0f}, {64.0f, 64.0f, 64.0f}, 1, "stone");
    Face degenerate;
    degenerate.p0 = {0.0f, 0.0f, 0.0f};
    degenerate.p1 = {16.0f, 0.0f, 0.0f};
    degenerate.p2 = {32.0f, 0.0f, 0.0f};
    degenerate.texture = "stone";
    box.faces.push_back(degenerate);

    const bool rebuiltValid = rebuildBrush(box);
    check(!rebuiltValid, "brush with a degenerate side is not valid");
    check(!box.valid, "invalid brush keeps valid=false");
    size_t polygonCount = 0;
    for (const Face& face : box.faces) {
        if (face.polygon.size() >= 3) {
            ++polygonCount;
        }
    }
    check(polygonCount == 6, "valid sides of an invalid brush still have polygons");
    check(box.bounds.valid() && nearly(box.bounds.maximum.x, 64.0f) &&
              nearly(box.bounds.maximum.z, 64.0f),
          "invalid brush still computes bounds from usable faces");
    check(isPointInsideBrushFootprint(box, Vec2{32.0f, 32.0f}),
          "invalid brush remains pickable in Top view");
    check(!isPointInsideBrushFootprint(box, Vec2{-8.0f, 32.0f}),
          "invalid brush picking rejects points outside its footprint");
}

void testPatchRoundTrip() {
    MapDocument document;
    document.newDocument();
    const int worldId = document.worldEntityId();

    Patch patch;
    patch.texture = "brick01";
    patch.width = 3;
    patch.height = 3;
    patch.points.assign(3, std::vector<PatchControlPoint>(3));
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            PatchControlPoint& point = patch.points[static_cast<size_t>(row)]
                                                 [static_cast<size_t>(col)];
            point.position = {static_cast<float>(col * 32),
                              static_cast<float>(row * 32),
                              (col == 1 || row == 1) ? 16.0f : 0.0f};
            point.u = static_cast<float>(col * 64);
            point.v = static_cast<float>(row * 64);
        }
    }
    Patch& added = document.addPatch(std::move(patch), worldId);
    check(added.valid, "created patch is valid");
    check(added.tessCols == 5 && added.tessRows == 5, "3x3 patch tessellates to 5x5");
    check(added.vertices.size() == 25, "patch vertex count");
    check(added.triangleIndices.size() == 4 * 4 * 6, "patch triangle index count");
    check(added.bounds.valid(), "patch has bounds");

    Patch def3;
    def3.texture = "metal";
    def3.width = 3;
    def3.height = 3;
    def3.patchDef3 = true;
    def3.subdivX = 3;
    def3.subdivY = 2;
    def3.points.assign(3, std::vector<PatchControlPoint>(3));
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            PatchControlPoint& point = def3.points[static_cast<size_t>(row)]
                                                  [static_cast<size_t>(col)];
            point.position = {static_cast<float>(100 + col * 16),
                              static_cast<float>(row * 16), 0.0f};
            point.u = static_cast<float>(col * 8);
            point.v = static_cast<float>(row * 8);
        }
    }
    Patch& addedDef3 = document.addPatch(std::move(def3), worldId);
    check(addedDef3.valid, "patchDef3 is valid");
    check(addedDef3.tessCols == 4 && addedDef3.tessRows == 3,
          "patchDef3 honours explicit subdivision");

    Patch& first = document.patches.front();
    fitPatchTexture(first, 64, 32);
    check(nearly(first.points.front().front().u, 0.0f) &&
              nearly(first.points.front().back().u, 64.0f) &&
              nearly(first.points.back().front().v, 32.0f),
          "fitPatchTexture maps control UVs to texture dimensions");

    const std::string text = saveMapToString(document);
    check(text.find("patchDef2") != std::string::npos, "patchDef2 is written");
    check(text.find("patchDef3") != std::string::npos, "patchDef3 is written");

    MapParseResult loaded = parseMapText(text);
    if (!loaded.ok) {
        std::printf("  patch map error: %s\n", loaded.error.c_str());
    }
    check(loaded.ok, "map with patches parses again");
    if (loaded.ok) {
        check(loaded.document.patches.size() == 2, "roundtrip patch count");
        if (loaded.document.patches.size() == 2) {
            const Patch& loaded2 = loaded.document.patches[0];
            const Patch& loaded3 = loaded.document.patches[1];
            check(loaded2.texture == "brick01", "roundtrip patchDef2 texture");
            check(loaded2.width == 3 && loaded2.height == 3, "roundtrip patchDef2 dimensions");
            check(loaded2.points.size() == 3 && loaded2.points[0].size() == 3,
                  "roundtrip patchDef2 control grid");
            check(nearly(loaded2.points[1][1].position.z, 16.0f),
                  "roundtrip patch control point position");
            check(nearly(loaded2.points[0][2].u, 64.0f),
                  "roundtrip patch control point UV");
            check(loaded2.valid && loaded2.vertices.size() == 25,
                  "roundtrip patchDef2 retessellates");
            check(loaded3.patchDef3 && loaded3.subdivX == 3 && loaded3.subdivY == 2,
                  "roundtrip patchDef3 subdivision");
            check(loaded3.tessCols == 4 && loaded3.tessRows == 3,
                  "roundtrip patchDef3 tessellation");
        }
        check(saveMapToString(loaded.document) == text, "patch serialization is deterministic");
    }
}

void testDisplacementRoundTrip() {
    MapDocument document;
    document.newDocument();
    const int worldId = document.worldEntityId();
    Brush box = makeBoxBrush({0.0f, 0.0f, 0.0f}, {128.0f, 128.0f, 128.0f}, worldId,
                             "floor");
    check(box.valid, "displacement test box is valid");
    Face* topFace = nullptr;
    for (Face& face : box.faces) {
        if (face.normal.z > 0.9f) {
            topFace = &face;
            break;
        }
    }
    check(topFace != nullptr, "box has a top face");
    if (topFace == nullptr) {
        return;
    }
    makeFaceDisplacement(*topFace, 2);
    check(topFace->displacement.enabled, "makeFaceDisplacement enables displacement");
    check(topFace->displacement.gridPoints.size() == 25, "power 2 displacement is 5x5");
    offsetFaceDisplacement(*topFace, 16.0f);
    topFace->displacement.distances[0] = 32.0f;
    topFace->displacement.alphas[1] = 0.5f;
    topFace->displacement.triangleTags[0] = 1;
    topFace->displacement.rebuild(*topFace);
    rebuildBrush(box);
    check(box.valid, "brush with displacement is valid");
    check(box.bounds.maximum.z > 140.0f, "displacement expands brush bounds");

    document.addBrush(std::move(box), worldId);
    const std::string text = saveMapToString(document);
    check(text.find("dispinfo") != std::string::npos, "dispinfo block is written");
    check(text.find("triangle_tags") != std::string::npos, "dispinfo triangle tags written");

    MapParseResult loaded = parseMapText(text);
    if (!loaded.ok) {
        std::printf("  displacement map error: %s\n", loaded.error.c_str());
    }
    check(loaded.ok, "map with displacement parses again");
    if (loaded.ok && !loaded.document.brushes.empty()) {
        bool found = false;
        for (const Face& face : loaded.document.brushes.front().faces) {
            if (!face.displacement.enabled) {
                continue;
            }
            found = true;
            check(face.displacement.power == 2, "roundtrip displacement power");
            check(face.displacement.distances.size() == 25, "roundtrip displacement distances");
            check(nearly(face.displacement.distances[0], 32.0f), "roundtrip displacement offset");
            check(nearly(face.displacement.distances[5], 16.0f),
                  "roundtrip displacement uniform offset");
            check(nearly(face.displacement.alphas[1], 0.5f), "roundtrip displacement alphas");
            check(face.displacement.triangleTags[0] == 1, "roundtrip displacement triangle tags");
            check(face.displacement.gridPoints.size() == 25, "roundtrip displacement mesh");
            check(face.displacement.triangleIndices.size() == 96,
                  "roundtrip displacement triangles");
            check(face.displacement.bounds.valid() && face.displacement.bounds.maximum.z > 140.0f,
                  "roundtrip displacement bounds");
        }
        check(found, "roundtrip finds displaced face");
    }
}

void testEntityTransformsWithGeometry() {
    MapDocument document;
    document.newDocument();
    Entity entity;
    entity.setProperty("classname", "func_wall");
    setEntityOrigin(entity, Vec3{0.0f, 0.0f, 0.0f});
    Entity& added = document.addEntity(std::move(entity));
    const int entityId = added.id;

    Brush box = makeBoxBrush({0.0f, 0.0f, 0.0f}, {32.0f, 32.0f, 32.0f}, entityId,
                             "stone");
    document.addBrush(std::move(box), entityId);

    Patch patch;
    patch.texture = "stone";
    patch.width = 3;
    patch.height = 3;
    patch.points.assign(3, std::vector<PatchControlPoint>(3));
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            PatchControlPoint& point = patch.points[static_cast<size_t>(row)]
                                                 [static_cast<size_t>(col)];
            point.position = {static_cast<float>(col * 16),
                              static_cast<float>(row * 16), 0.0f};
        }
    }
    document.addPatch(std::move(patch), entityId);
    check(document.entityHasBrushes(entityId), "entity owns brush geometry");
    check(document.entityHasPatches(entityId), "entity owns patch geometry");
    const AABB entityBox = document.entityBounds(entityId);
    check(entityBox.valid() && nearly(entityBox.maximum.z, 32.0f),
          "entity bounds include brushes and patches");

    translateEntity(document, entityId, Vec3{10.0f, 20.0f, 30.0f});
    Vec3 origin;
    check(parseEntityOrigin(*document.entityById(entityId), origin) && nearly(origin.x, 10.0f) &&
              nearly(origin.y, 20.0f) && nearly(origin.z, 30.0f),
          "translateEntity moves entity origin");
    check(nearly(document.brushes.front().bounds.minimum.x, 10.0f) &&
              nearly(document.brushes.front().bounds.minimum.z, 30.0f),
          "translateEntity moves attached brushes");
    check(nearly(document.patches.front().bounds.minimum.x, 10.0f) &&
              nearly(document.patches.front().bounds.minimum.y, 20.0f),
          "translateEntity moves attached patches");

    rotateEntity(document, entityId, Vec3{10.0f, 20.0f, 30.0f}, Vec3{0.0f, 0.0f, 1.0f},
                 90.0f);
    const AABB rotatedBrush = document.brushes.front().bounds;
    check(rotatedBrush.valid() && nearly(rotatedBrush.minimum.x, -22.0f) &&
              nearly(rotatedBrush.maximum.x, 10.0f) && nearly(rotatedBrush.minimum.y, 20.0f) &&
              nearly(rotatedBrush.maximum.y, 52.0f),
          "rotateEntity rotates attached brushes around the pivot");
    const AABB rotatedPatch = document.patches.front().bounds;
    check(rotatedPatch.valid() && nearly(rotatedPatch.minimum.x, -22.0f) &&
              nearly(rotatedPatch.maximum.y, 52.0f),
          "rotateEntity rotates attached patches around the pivot");
    check(parseEntityOrigin(*document.entityById(entityId), origin) && nearly(origin.x, 10.0f) &&
              nearly(origin.y, 20.0f) && nearly(origin.z, 30.0f),
          "rotateEntity keeps an on-pivot origin fixed");
}

} // namespace

int main() {
    testBoxAndRoundTrip();
    testEntitySpawnAndRoundTrip();
    testStandardQuakeInput();
    testValveAxesRoundTrip();
    testBadMap();
    testRayPick();
    testRotateBrush();
    testConcavePolygonTriangulation();
    testInvalidBrushStillRenderable();
    testPatchRoundTrip();
    testDisplacementRoundTrip();
    testEntityTransformsWithGeometry();

    if (g_failures == 0) {
        std::printf("All map tests passed.\n");
        return 0;
    }
    std::printf("%d test(s) failed.\n", g_failures);
    return 1;
}

