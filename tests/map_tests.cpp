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

} // namespace

int main() {
    testBoxAndRoundTrip();
    testEntitySpawnAndRoundTrip();
    testStandardQuakeInput();
    testValveAxesRoundTrip();
    testBadMap();
    testRayPick();
    testRotateBrush();

    if (g_failures == 0) {
        std::printf("All map tests passed.\n");
        return 0;
    }
    std::printf("%d test(s) failed.\n", g_failures);
    return 1;
}

