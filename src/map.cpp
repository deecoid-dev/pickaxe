#include "map.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <unordered_set>

namespace px {
namespace {

constexpr float kGeometryEpsilon = 0.05f;

std::string lowerAscii(std::string_view value) {
    std::string result(value);
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return result;
}

bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string formatFloat(float value) {
    if (std::fabs(value) < 0.0000005f) {
        value = 0.0f;
    }
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.6f", static_cast<double>(value));
    std::string text(buffer);
    while (!text.empty() && text.back() == '0') {
        text.pop_back();
    }
    if (!text.empty() && text.back() == '.') {
        text.pop_back();
    }
    if (text == "-0") {
        text = "0";
    }
    return text.empty() ? "0" : text;
}

std::string formatVec3(const Vec3& value) {
    return formatFloat(value.x) + " " + formatFloat(value.y) + " " + formatFloat(value.z);
}

std::string filenameUtf8(const std::filesystem::path& path) {
    const auto text = path.filename().u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

std::string sanitizeTextureName(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (char c : value) {
        if (std::isspace(static_cast<unsigned char>(c)) || c == '"' || c == '{' || c == '}') {
            result.push_back('_');
        } else {
            result.push_back(c);
        }
    }
    if (result.empty()) {
        result = kUnassignedTexture;
    }
    return result;
}

std::string sanitizePropertyValue(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (char c : value) {
        if (c == '"' || c == '\r' || c == '\n') {
            result.push_back('\'');
        } else {
            result.push_back(c);
        }
    }
    return result;
}

void appendUniquePolygonPoint(std::vector<Vec3>& points, const Vec3& point) {
    for (const Vec3& existing : points) {
        if (lengthSquared(existing - point) < 0.0025f) {
            return;
        }
    }
    points.push_back(point);
}

Face makeFaceWithOutwardNormal(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& outward,
                               const std::string& texture) {
    Face face = makeFaceFromPoints(a, b, c, texture);
    if (face.planeValid && dot(face.normal, outward) < 0.0f) {
        std::swap(face.p1, face.p2);
        face.updatePlaneFromPoints();
    }
    setDefaultTextureAxes(face);
    return face;
}

Vec3 rotateVectorAroundAxis(const Vec3& vector, const Vec3& axis, float angleRadians) {
    const float cosAngle = std::cos(angleRadians);
    const float sinAngle = std::sin(angleRadians);
    return vector * cosAngle + cross(axis, vector) * sinAngle +
           axis * (dot(axis, vector) * (1.0f - cosAngle));
}

Vec3 rotatePointAroundAxis(const Vec3& point, const Vec3& center, const Vec3& axis,
                           float angleRadians) {
    return center + rotateVectorAroundAxis(point - center, axis, angleRadians);
}

// ---------------------------------------------------------------------------
// Tokenizer for .map files
// ---------------------------------------------------------------------------

struct Token {
    std::string text;
    bool quoted = false;
    int line = 1;
};

class TokenStream {
public:
    explicit TokenStream(std::string_view source) : source_(source) {}

    bool next(Token& token) {
        if (!skipSpaceAndComments()) {
            return false;
        }
        if (position_ >= source_.size()) {
            return false;
        }

        token.line = line_;
        token.quoted = false;
        const char c = source_[position_];
        if (c == '"') {
            token.quoted = true;
            ++position_;
            std::string value;
            while (position_ < source_.size()) {
                const char ch = source_[position_++];
                if (ch == '\\' && position_ < source_.size() && source_[position_] == '"') {
                    value.push_back('"');
                    ++position_;
                    continue;
                }
                if (ch == '"') {
                    token.text = std::move(value);
                    return true;
                }
                if (ch == '\n') {
                    ++line_;
                }
                value.push_back(ch);
            }
            error_ = "Unterminated quoted string";
            return false;
        }

        if (std::strchr("{}()[]", c) != nullptr) {
            token.text.assign(1, c);
            ++position_;
            return true;
        }

        std::string value;
        while (position_ < source_.size()) {
            const char ch = source_[position_];
            if (std::isspace(static_cast<unsigned char>(ch)) ||
                std::strchr("{}()[]\"", ch) != nullptr) {
                break;
            }
            value.push_back(ch);
            ++position_;
        }
        if (value.empty()) {
            // Should not happen, but never allow an infinite loop on odd input.
            ++position_;
            return next(token);
        }
        token.text = std::move(value);
        return true;
    }

    bool peek(Token& token) {
        const size_t savedPosition = position_;
        const int savedLine = line_;
        const bool ok = next(token);
        position_ = savedPosition;
        line_ = savedLine;
        return ok;
    }

    const std::string& error() const { return error_; }

private:
    bool skipSpaceAndComments() {
        for (;;) {
            while (position_ < source_.size() &&
                   std::isspace(static_cast<unsigned char>(source_[position_]))) {
                if (source_[position_] == '\n') {
                    ++line_;
                }
                ++position_;
            }
            if (position_ + 1 < source_.size() && source_[position_] == '/' &&
                source_[position_ + 1] == '/') {
                position_ += 2;
                while (position_ < source_.size() && source_[position_] != '\n') {
                    ++position_;
                }
                continue;
            }
            break;
        }
        return true;
    }

    std::string_view source_;
    size_t position_ = 0;
    int line_ = 1;
    std::string error_;
};

bool tokenToFloat(const Token& token, float& value) {
    if (token.text.empty()) {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    const float parsed = std::strtof(token.text.c_str(), &end);
    if (end == token.text.c_str() || *end != '\0' || errno == ERANGE || !std::isfinite(parsed)) {
        return false;
    }
    value = parsed;
    return true;
}

class MapParser {
public:
    MapParser(std::string_view text, MapDocument& document) : tokens_(text), document_(document) {}

    bool parse(std::string& error) {
        Token token;
        while (tokens_.next(token)) {
            if (token.text != "{") {
                error = lineError(token.line, "Expected '{' to begin an entity");
                return false;
            }
            if (!parseEntity()) {
                error = error_;
                return false;
            }
        }
        if (!tokens_.error().empty()) {
            error = error_;
            return false;
        }
        if (document_.entities.empty()) {
            error = "The map does not contain any entities";
            return false;
        }

        if (!document_.worldEntity()) {
            Entity world;
            world.id = document_.nextEntityId++;
            world.setProperty("classname", "worldspawn");
            world.setProperty("mapversion", "220");
            document_.entities.insert(document_.entities.begin(), std::move(world));
        } else if (document_.worldEntity()->findProperty("mapversion") == nullptr) {
            document_.worldEntity()->setProperty("mapversion", "220");
        }

        if (sawValve_ && sawStandard_) {
            document_.sourceFormat = "Valve 220 / Quake (mixed)";
        } else if (sawValve_) {
            document_.sourceFormat = "Valve 220";
        } else if (sawStandard_) {
            document_.sourceFormat = "Quake (standard)";
        } else {
            document_.sourceFormat = "Valve 220";
        }
        document_.modified = false;
        return true;
    }

private:
    std::string lineError(int line, std::string message) const {
        return "Line " + std::to_string(line) + ": " + std::move(message);
    }

    bool expect(const char* expected, int line = 0) {
        Token token;
        if (!tokens_.next(token)) {
            error_ = !tokens_.error().empty()
                         ? tokens_.error()
                         : lineError(line ? line : 1, std::string("Expected '") + expected + "'");
            return false;
        }
        if (token.text != expected) {
            error_ = lineError(token.line, std::string("Expected '") + expected + "', found '" +
                                                token.text + "'");
            return false;
        }
        return true;
    }

    bool readNumber(float& value, const char* what) {
        Token token;
        if (!tokens_.next(token)) {
            error_ = !tokens_.error().empty() ? tokens_.error() : std::string("Expected ") + what;
            return false;
        }
        if (!tokenToFloat(token, value)) {
            error_ = lineError(token.line, "Invalid " + std::string(what) + " '" + token.text + "'");
            return false;
        }
        return true;
    }

    bool readPoint(Vec3& point, bool openingParenAlreadyRead) {
        if (!openingParenAlreadyRead && !expect("(")) {
            return false;
        }
        if (!readNumber(point.x, "X coordinate") || !readNumber(point.y, "Y coordinate") ||
            !readNumber(point.z, "Z coordinate")) {
            return false;
        }
        return expect(")");
    }

    bool parseEntity() {
        Entity entity;
        entity.id = document_.nextEntityId++;
        const size_t entityIndex = document_.entities.size();
        document_.entities.push_back(entity);
        const int entityId = entity.id;
        const size_t brushCountBefore = document_.brushes.size();
        const size_t propertyCountBefore = document_.entities[entityIndex].properties.size();

        Token token;
        while (tokens_.next(token)) {
            if (token.text == "}") {
                if (document_.entities[entityIndex].properties.size() == propertyCountBefore &&
                    document_.brushes.size() == brushCountBefore) {
                    document_.entities.erase(document_.entities.begin() +
                                              static_cast<std::ptrdiff_t>(entityIndex));
                }
                return true;
            }
            if (token.text == "{") {
                if (!parseBrush(entityId)) {
                    return false;
                }
                continue;
            }
            if (!token.quoted) {
                error_ = lineError(token.line, "Expected a quoted property name");
                return false;
            }
            const int keyLine = token.line;
            const std::string key = token.text;
            Token value;
            if (!tokens_.next(value)) {
                error_ = !tokens_.error().empty() ? tokens_.error()
                                                  : lineError(keyLine, "Missing property value");
                return false;
            }
            if (!value.quoted && (value.text == "{" || value.text == "}" || value.text == "(" ||
                                  value.text == ")" || value.text == "[" || value.text == "]")) {
                error_ = lineError(value.line, "Invalid property value for '" + key + "'");
                return false;
            }
            document_.entities[entityIndex].properties.emplace_back(key, value.text);
        }
        error_ = !tokens_.error().empty() ? tokens_.error() : "Unexpected end of file in entity";
        return false;
    }

    bool parseBrush(int entityId) {
        Brush brush;
        brush.entityId = entityId;

        Token token;
        while (tokens_.next(token)) {
            if (token.text == "}") {
                if (brush.faces.empty()) {
                    error_ = lineError(token.line, "Brush has no sides");
                    return false;
                }
                rebuildBrush(brush);
                brush.id = document_.nextBrushId++;
                document_.brushes.push_back(std::move(brush));
                return true;
            }
            if (token.text != "(") {
                error_ = lineError(token.line, "Expected a brush side starting with '('");
                return false;
            }

            Face face;
            if (!parseSide(face, token.line)) {
                return false;
            }
            brush.faces.push_back(std::move(face));
        }
        error_ = !tokens_.error().empty() ? tokens_.error() : "Unexpected end of file in brush";
        return false;
    }

    bool parseSide(Face& face, int sideLine) {
        if (!readPoint(face.p0, true) || !expect("(") || !readPoint(face.p1, true) ||
            !expect("(") || !readPoint(face.p2, true)) {
            return false;
        }

        Token textureToken;
        if (!tokens_.next(textureToken)) {
            error_ = !tokens_.error().empty() ? tokens_.error()
                                              : lineError(sideLine, "Missing texture name");
            return false;
        }
        if (textureToken.text == "(" || textureToken.text == "}") {
            error_ = lineError(textureToken.line, "Missing texture name");
            return false;
        }
        face.texture = textureToken.text.empty() ? kUnassignedTexture : textureToken.text;

        if (!face.updatePlaneFromPoints()) {
            error_ = lineError(sideLine, "Degenerate plane (all three points are collinear)");
            return false;
        }
        setDefaultTextureAxes(face);

        Token next;
        if (!tokens_.peek(next)) {
            error_ = !tokens_.error().empty() ? tokens_.error()
                                              : lineError(sideLine, "Incomplete brush side");
            return false;
        }

        if (next.text == "[") {
            sawValve_ = true;
            if (!expect("[")) {
                return false;
            }
            if (!readNumber(face.uAxis.x, "U axis X") || !readNumber(face.uAxis.y, "U axis Y") ||
                !readNumber(face.uAxis.z, "U axis Z") ||
                !readNumber(face.uOffset, "U offset") || !expect("]") || !expect("[") ||
                !readNumber(face.vAxis.x, "V axis X") || !readNumber(face.vAxis.y, "V axis Y") ||
                !readNumber(face.vAxis.z, "V axis Z") ||
                !readNumber(face.vOffset, "V offset") || !expect("]") ||
                !readNumber(face.rotation, "rotation") ||
                !readNumber(face.uScale, "U scale") ||
                !readNumber(face.vScale, "V scale")) {
                return false;
            }
            if (lengthSquared(face.uAxis) < 1e-8f || lengthSquared(face.vAxis) < 1e-8f) {
                setDefaultTextureAxes(face);
            }
        } else {
            sawStandard_ = true;
            float xOffset = 0.0f;
            float yOffset = 0.0f;
            if (!readNumber(xOffset, "X offset") || !readNumber(yOffset, "Y offset") ||
                !readNumber(face.rotation, "rotation") ||
                !readNumber(face.uScale, "X scale") ||
                !readNumber(face.vScale, "Y scale")) {
                return false;
            }
            if (face.uScale == 0.0f) {
                face.uScale = 1.0f;
            }
            if (face.vScale == 0.0f) {
                face.vScale = 1.0f;
            }
            // Quake's offsets are in texels. Convert them to our world-space
            // offsets so the preview is as close as reasonably possible.
            face.uOffset = xOffset * face.uScale;
            face.vOffset = yOffset * face.vScale;
        }

        // Some formats append extra fields (surface flags, contents, ...).
        // Ignore them until the next side or the end of the brush.
        for (;;) {
            Token extra;
            if (!tokens_.peek(extra)) {
                break;
            }
            if (extra.text == "(" || extra.text == "}") {
                break;
            }
            if (!tokens_.next(extra)) {
                break;
            }
        }
        return true;
    }

    TokenStream tokens_;
    MapDocument& document_;
    std::string error_;
    bool sawValve_ = false;
    bool sawStandard_ = false;
};

} // namespace

// ---------------------------------------------------------------------------
// Face / brush geometry
// ---------------------------------------------------------------------------

bool Face::updatePlaneFromPoints() {
    const Plane plane = planeFromPoints(p0, p1, p2);
    if (!plane.valid) {
        planeValid = false;
        return false;
    }
    normal = plane.normal;
    dist = plane.dist;
    planeValid = true;
    return true;
}

Vec2 Face::textureCoord(const Vec3& point, int textureWidth, int textureHeight) const {
    const float width = static_cast<float>(std::max(textureWidth, 1));
    const float height = static_cast<float>(std::max(textureHeight, 1));
    const float scaleU = std::fabs(uScale) < 1e-6f ? 1.0f : uScale;
    const float scaleV = std::fabs(vScale) < 1e-6f ? 1.0f : vScale;

    float s = dot(point, uAxis) + uOffset;
    float t = dot(point, vAxis) + vOffset;
    if (std::fabs(rotation) > 0.0001f) {
        const float angle = radians(rotation);
        const float c = std::cos(angle);
        const float sn = std::sin(angle);
        const float rotatedS = s * c - t * sn;
        const float rotatedT = s * sn + t * c;
        s = rotatedS;
        t = rotatedT;
    }
    return {s / (scaleU * width), t / (scaleV * height)};
}

std::string Entity::classname() const {
    if (const std::string* value = findProperty("classname")) {
        return *value;
    }
    return {};
}

const std::string* Entity::findProperty(std::string_view key) const {
    for (const auto& [name, value] : properties) {
        if (iequals(name, key)) {
            return &value;
        }
    }
    return nullptr;
}

void Entity::setProperty(std::string key, std::string value) {
    for (auto& [name, existingValue] : properties) {
        if (iequals(name, key)) {
            existingValue = std::move(value);
            return;
        }
    }
    properties.emplace_back(std::move(key), std::move(value));
}

bool parseEntityOrigin(const Entity& entity, Vec3& origin) {
    const std::string* text = entity.findProperty("origin");
    if (text == nullptr) {
        return false;
    }
    std::istringstream input(*text);
    input.imbue(std::locale::classic());
    Vec3 parsed;
    if (!(input >> parsed.x >> parsed.y >> parsed.z)) {
        return false;
    }
    std::string trailing;
    if (input >> trailing) {
        return false;
    }
    if (!isFinite(parsed)) {
        return false;
    }
    origin = parsed;
    return true;
}

void setEntityOrigin(Entity& entity, const Vec3& origin) {
    entity.setProperty("origin", formatVec3(origin));
}

Face makeFaceFromPoints(const Vec3& p0, const Vec3& p1, const Vec3& p2, std::string texture) {
    Face face;
    face.p0 = p0;
    face.p1 = p1;
    face.p2 = p2;
    face.texture = texture.empty() ? kUnassignedTexture : std::move(texture);
    face.updatePlaneFromPoints();
    setDefaultTextureAxes(face);
    return face;
}

void setDefaultTextureAxes(Face& face) {
    const Vec3 normal = normalize(face.normal);
    if (std::fabs(normal.z) > 0.95f) {
        face.uAxis = {1.0f, 0.0f, 0.0f};
        face.vAxis = {0.0f, 1.0f, 0.0f};
    } else {
        face.uAxis = normalize(cross(Vec3{0.0f, 0.0f, 1.0f}, normal));
        if (lengthSquared(face.uAxis) < 1e-8f) {
            face.uAxis = {1.0f, 0.0f, 0.0f};
        }
        face.vAxis = normalize(cross(normal, face.uAxis));
        if (lengthSquared(face.vAxis) < 1e-8f) {
            face.vAxis = {0.0f, 0.0f, 1.0f};
        }
    }
}

void resetTextureAlignment(Face& face) {
    setDefaultTextureAxes(face);
    face.uOffset = 0.0f;
    face.vOffset = 0.0f;
    face.rotation = 0.0f;
    face.uScale = 1.0f;
    face.vScale = 1.0f;
}

void fitTextureToFace(Face& face, int textureWidth, int textureHeight) {
    if (textureWidth <= 0 || textureHeight <= 0 || face.polygon.empty()) {
        return;
    }
    face.rotation = 0.0f;
    face.uAxis = normalize(face.uAxis);
    face.vAxis = normalize(face.vAxis);
    if (lengthSquared(face.uAxis) < 1e-8f || lengthSquared(face.vAxis) < 1e-8f) {
        setDefaultTextureAxes(face);
    }

    float minU = std::numeric_limits<float>::max();
    float minV = std::numeric_limits<float>::max();
    float maxU = std::numeric_limits<float>::lowest();
    float maxV = std::numeric_limits<float>::lowest();
    for (const Vec3& point : face.polygon) {
        const float u = dot(point, face.uAxis);
        const float v = dot(point, face.vAxis);
        minU = std::min(minU, u);
        minV = std::min(minV, v);
        maxU = std::max(maxU, u);
        maxV = std::max(maxV, v);
    }
    const float extentU = maxU - minU;
    const float extentV = maxV - minV;
    if (extentU < 0.001f || extentV < 0.001f) {
        return;
    }

    face.uOffset = -minU;
    face.vOffset = -minV;
    face.uScale = extentU / static_cast<float>(std::max(textureWidth, 1));
    face.vScale = extentV / static_cast<float>(std::max(textureHeight, 1));
}

void offsetTextureToBrushCenter(Face& face, const Vec3& center) {
    const float currentU = dot(center, face.uAxis) + face.uOffset;
    const float currentV = dot(center, face.vAxis) + face.vOffset;
    const float width = std::fabs(face.uScale) < 1e-6f ? 1.0f : face.uScale;
    const float height = std::fabs(face.vScale) < 1e-6f ? 1.0f : face.vScale;
    face.uOffset -= currentU;
    face.vOffset -= currentV;
    (void)width;
    (void)height;
}

bool rebuildBrush(Brush& brush) {
    brush.valid = false;
    brush.bounds = AABB{};

    struct PlaneInfo {
        Plane plane;
        bool valid = false;
    };
    std::vector<PlaneInfo> planes;
    planes.reserve(brush.faces.size());

    for (Face& face : brush.faces) {
        face.polygon.clear();
        if (!face.planeValid) {
            face.updatePlaneFromPoints();
        }
        PlaneInfo info;
        if (face.planeValid) {
            info.plane.normal = face.normal;
            info.plane.dist = face.dist;
            info.plane.valid = true;
            info.valid = true;
        }
        planes.push_back(info);
    }

    std::vector<Vec3> vertices;
    const size_t planeCount = planes.size();
    for (size_t i = 0; i < planeCount; ++i) {
        if (!planes[i].valid) {
            continue;
        }
        for (size_t j = i + 1; j < planeCount; ++j) {
            if (!planes[j].valid) {
                continue;
            }
            for (size_t k = j + 1; k < planeCount; ++k) {
                if (!planes[k].valid) {
                    continue;
                }
                Vec3 point;
                if (!intersectPlanes(planes[i].plane, planes[j].plane, planes[k].plane, point)) {
                    continue;
                }
                bool inside = true;
                for (const PlaneInfo& info : planes) {
                    if (!info.valid) {
                        continue;
                    }
                    if (dot(info.plane.normal, point) > info.plane.dist + kGeometryEpsilon) {
                        inside = false;
                        break;
                    }
                }
                if (!inside) {
                    continue;
                }
                bool duplicate = false;
                for (const Vec3& existing : vertices) {
                    if (lengthSquared(existing - point) < 0.0025f) {
                        duplicate = true;
                        break;
                    }
                }
                if (!duplicate) {
                    vertices.push_back(point);
                }
            }
        }
    }

    if (vertices.size() < 4) {
        return false;
    }
    for (const Vec3& vertex : vertices) {
        brush.bounds.expand(vertex);
    }

    bool allFacesValid = true;
    for (Face& face : brush.faces) {
        if (!face.planeValid) {
            allFacesValid = false;
            continue;
        }
        std::vector<Vec3> polygon;
        for (const Vec3& vertex : vertices) {
            if (std::fabs(dot(face.normal, vertex) - face.dist) <= kGeometryEpsilon * 2.0f) {
                appendUniquePolygonPoint(polygon, vertex);
            }
        }
        if (polygon.size() < 3) {
            allFacesValid = false;
            continue;
        }
        sortPolygon(polygon, face.normal);
        face.polygon = std::move(polygon);
    }

    brush.valid = allFacesValid && !brush.faces.empty();
    return brush.valid;
}

Brush makeBoxBrush(const Vec3& minimum, const Vec3& maximum, int entityId,
                   const std::string& texture) {
    const Vec3 lo{std::min(minimum.x, maximum.x), std::min(minimum.y, maximum.y),
                  std::min(minimum.z, maximum.z)};
    const Vec3 hi{std::max(minimum.x, maximum.x), std::max(minimum.y, maximum.y),
                  std::max(minimum.z, maximum.z)};

    Brush brush;
    brush.entityId = entityId;
    brush.faces.reserve(6);

    brush.faces.push_back(makeFaceWithOutwardNormal(
        {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {1, 0, 0}, texture));
    brush.faces.push_back(makeFaceWithOutwardNormal(
        {lo.x, hi.y, lo.z}, {lo.x, lo.y, lo.z}, {lo.x, lo.y, hi.z}, {-1, 0, 0}, texture));
    brush.faces.push_back(makeFaceWithOutwardNormal(
        {lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {0, 1, 0}, texture));
    brush.faces.push_back(makeFaceWithOutwardNormal(
        {hi.x, lo.y, lo.z}, {lo.x, lo.y, lo.z}, {lo.x, lo.y, hi.z}, {0, -1, 0}, texture));
    brush.faces.push_back(makeFaceWithOutwardNormal(
        {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {0, 0, 1}, texture));
    brush.faces.push_back(makeFaceWithOutwardNormal(
        {lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, lo.y, lo.z}, {0, 0, -1}, texture));

    rebuildBrush(brush);
    return brush;
}

void translateBrush(Brush& brush, const Vec3& offset) {
    for (Face& face : brush.faces) {
        face.p0 += offset;
        face.p1 += offset;
        face.p2 += offset;
        face.dist += dot(face.normal, offset);
        for (Vec3& point : face.polygon) {
            point += offset;
        }
    }
    if (brush.bounds.valid()) {
        brush.bounds.minimum += offset;
        brush.bounds.maximum += offset;
    }
}

void rotateBrush(Brush& brush, const Vec3& center, const Vec3& axis, float degrees) {
    const Vec3 direction = normalize(axis);
    if (lengthSquared(direction) < 1e-8f || std::fabs(degrees) < 1e-6f) {
        return;
    }
    const float angle = radians(degrees);
    for (Face& face : brush.faces) {
        const Vec3 previousU = face.uAxis;
        const Vec3 previousV = face.vAxis;
        face.p0 = rotatePointAroundAxis(face.p0, center, direction, angle);
        face.p1 = rotatePointAroundAxis(face.p1, center, direction, angle);
        face.p2 = rotatePointAroundAxis(face.p2, center, direction, angle);
        face.uAxis = rotateVectorAroundAxis(previousU, direction, angle);
        face.vAxis = rotateVectorAroundAxis(previousV, direction, angle);
        // Keep the texture anchored to the rotated surface: dot(P_new, U_new)
        // must equal dot(P_old, U_old) for points that rotate with the brush.
        face.uOffset += dot(center, previousU - face.uAxis);
        face.vOffset += dot(center, previousV - face.vAxis);
        face.updatePlaneFromPoints();
    }
    rebuildBrush(brush);
}

std::string faceNormalLabel(const Face& face) {
    const Vec3 n = face.normal;
    const float ax = std::fabs(n.x);
    const float ay = std::fabs(n.y);
    const float az = std::fabs(n.z);
    if (ax >= ay && ax >= az) {
        return n.x >= 0.0f ? "+X" : "-X";
    }
    if (ay >= ax && ay >= az) {
        return n.y >= 0.0f ? "+Y" : "-Y";
    }
    return n.z >= 0.0f ? "+Z" : "-Z";
}

std::vector<Vec2> brushFootprintHull(const Brush& brush) {
    std::vector<Vec2> points;
    for (const Face& face : brush.faces) {
        for (const Vec3& vertex : face.polygon) {
            const Vec2 point{vertex.x, vertex.y};
            bool duplicate = false;
            for (const Vec2& existing : points) {
                if (std::fabs(existing.x - point.x) < 0.001f &&
                    std::fabs(existing.y - point.y) < 0.001f) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                points.push_back(point);
            }
        }
    }
    if (points.size() < 3) {
        return {};
    }
    std::sort(points.begin(), points.end(), [](const Vec2& a, const Vec2& b) {
        return a.x < b.x || (a.x == b.x && a.y < b.y);
    });
    auto crossZ = [](const Vec2& o, const Vec2& a, const Vec2& b) {
        return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
    };
    std::vector<Vec2> hull(points.size() * 2);
    size_t count = 0;
    for (const Vec2& point : points) {
        while (count >= 2 && crossZ(hull[count - 2], hull[count - 1], point) <= 0.0f) {
            --count;
        }
        hull[count++] = point;
    }
    const size_t lower = count + 1;
    for (size_t i = points.size() - 1; i-- > 0;) {
        const Vec2& point = points[i];
        while (count >= lower && crossZ(hull[count - 2], hull[count - 1], point) <= 0.0f) {
            --count;
        }
        hull[count++] = point;
    }
    hull.resize(count > 0 ? count - 1 : 0);
    return hull;
}

bool isPointInsideBrushFootprint(const Brush& brush, const Vec2& point) {
    const std::vector<Vec2> hull = brushFootprintHull(brush);
    if (hull.size() < 3) {
        return false;
    }
    for (size_t i = 0; i < hull.size(); ++i) {
        const Vec2& a = hull[i];
        const Vec2& b = hull[(i + 1) % hull.size()];
        if (cross(b - a, point - a) < -0.01f) {
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Map document
// ---------------------------------------------------------------------------

void MapDocument::newDocument() {
    filePath.clear();
    modified = false;
    sourceFormat = "Valve 220";
    entities.clear();
    brushes.clear();
    nextBrushId = 1;
    nextEntityId = 1;

    Entity world;
    world.id = nextEntityId++;
    world.setProperty("classname", "worldspawn");
    world.setProperty("mapversion", "220");
    entities.push_back(std::move(world));
}

Entity* MapDocument::worldEntity() {
    for (Entity& entity : entities) {
        if (iequals(entity.classname(), "worldspawn")) {
            return &entity;
        }
    }
    return nullptr;
}

const Entity* MapDocument::worldEntity() const {
    for (const Entity& entity : entities) {
        if (iequals(entity.classname(), "worldspawn")) {
            return &entity;
        }
    }
    return nullptr;
}

int MapDocument::worldEntityId() {
    if (Entity* world = worldEntity()) {
        return world->id;
    }
    Entity world;
    world.id = nextEntityId++;
    world.setProperty("classname", "worldspawn");
    world.setProperty("mapversion", "220");
    entities.insert(entities.begin(), std::move(world));
    return entities.front().id;
}

Entity* MapDocument::entityById(int id) {
    for (Entity& entity : entities) {
        if (entity.id == id) {
            return &entity;
        }
    }
    return nullptr;
}

const Entity* MapDocument::entityById(int id) const {
    for (const Entity& entity : entities) {
        if (entity.id == id) {
            return &entity;
        }
    }
    return nullptr;
}

Brush* MapDocument::brushById(int id) {
    for (Brush& brush : brushes) {
        if (brush.id == id) {
            return &brush;
        }
    }
    return nullptr;
}

const Brush* MapDocument::brushById(int id) const {
    for (const Brush& brush : brushes) {
        if (brush.id == id) {
            return &brush;
        }
    }
    return nullptr;
}

Brush& MapDocument::addBrush(Brush brush, int entityId) {
    if (entityId <= 0) {
        entityId = worldEntityId();
    }
    brush.entityId = entityId;
    brush.id = nextBrushId++;
    if (!brush.bounds.valid()) {
        rebuildBrush(brush);
    }
    brushes.push_back(std::move(brush));
    return brushes.back();
}

Brush* MapDocument::duplicateBrush(int id, Vec3 offset) {
    const Brush* source = brushById(id);
    if (source == nullptr) {
        return nullptr;
    }
    Brush copy = *source;
    copy.id = nextBrushId++;
    translateBrush(copy, offset);
    brushes.push_back(std::move(copy));
    return &brushes.back();
}

bool MapDocument::removeBrush(int id) {
    const auto it = std::find_if(brushes.begin(), brushes.end(),
                                 [id](const Brush& brush) { return brush.id == id; });
    if (it == brushes.end()) {
        return false;
    }
    brushes.erase(it);
    return true;
}

bool MapDocument::entityHasBrushes(int entityId) const {
    return std::any_of(brushes.begin(), brushes.end(),
                       [entityId](const Brush& brush) { return brush.entityId == entityId; });
}

Entity& MapDocument::addEntity(Entity entity) {
    entity.id = nextEntityId++;
    entities.push_back(std::move(entity));
    return entities.back();
}

bool MapDocument::removeEntity(int id) {
    const auto it = std::find_if(entities.begin(), entities.end(),
                                 [id](const Entity& entity) { return entity.id == id; });
    if (it == entities.end() || iequals(it->classname(), "worldspawn")) {
        return false;
    }
    entities.erase(it);
    brushes.erase(std::remove_if(brushes.begin(), brushes.end(),
                                 [id](const Brush& brush) { return brush.entityId == id; }),
                  brushes.end());
    return true;
}

std::string MapDocument::displayName() const {
    return filePath.empty() ? std::string("untitled.map") : filenameUtf8(filePath);
}

// ---------------------------------------------------------------------------
// .map loading / saving
// ---------------------------------------------------------------------------

MapParseResult loadMapFile(const std::filesystem::path& path) {
    MapParseResult result;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        result.error = "Could not open the map file";
        return result;
    }
    std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    if (text.empty()) {
        result.error = "The map file is empty";
        return result;
    }
    result = parseMapText(text);
    if (result.ok) {
        result.document.filePath = path;
        result.document.modified = false;
    }
    return result;
}

MapParseResult parseMapText(std::string_view text) {
    MapParseResult result;
    MapParser parser(text, result.document);
    if (!parser.parse(result.error)) {
        result.document = MapDocument{};
        return result;
    }
    result.ok = true;
    return result;
}

std::string saveMapToString(const MapDocument& document) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "// Game: Half-Life / GoldSource or Quake\n";
    out << "// Format: Valve 220\n";
    out << "// Generated by Pickaxe\n\n";

    std::vector<const Entity*> entityOrder;
    const Entity* world = document.worldEntity();
    if (world != nullptr) {
        entityOrder.push_back(world);
    }
    for (const Entity& entity : document.entities) {
        if (&entity != world) {
            entityOrder.push_back(&entity);
        }
    }
    if (entityOrder.empty()) {
        out << "{\n";
        out << "\"classname\" \"worldspawn\"\n";
        out << "\"mapversion\" \"220\"\n";
        out << "}\n";
        return out.str();
    }

    for (const Entity* entity : entityOrder) {
        out << "{\n";
        const bool isWorld = entity == world;
        const std::string* classname = entity->findProperty("classname");
        if (classname == nullptr) {
            out << "\"classname\" \"" << (isWorld ? "worldspawn" : "func_wall") << "\"\n";
        }
        if (isWorld && entity->findProperty("mapversion") == nullptr) {
            out << "\"mapversion\" \"220\"\n";
        }
        for (const auto& [key, value] : entity->properties) {
            out << '"' << sanitizePropertyValue(key) << "\" \"" << sanitizePropertyValue(value)
                << "\"\n";
        }

        for (const Brush& brush : document.brushes) {
            if (brush.entityId != entity->id || brush.faces.empty()) {
                continue;
            }

            // Make sure a brush only gets written if it has usable sides.
            std::vector<std::string> sideLines;
            sideLines.reserve(brush.faces.size());
            for (const Face& sourceFace : brush.faces) {
                Face face = sourceFace;
                if (!face.planeValid) {
                    face.updatePlaneFromPoints();
                }
                if (!face.planeValid) {
                    continue;
                }
                if (lengthSquared(face.uAxis) < 1e-8f || lengthSquared(face.vAxis) < 1e-8f) {
                    setDefaultTextureAxes(face);
                }
                const std::string texture =
                    sanitizeTextureName(face.texture.empty() ? kUnassignedTexture : face.texture);
                std::ostringstream side;
                side.imbue(std::locale::classic());
                side << "( " << formatVec3(face.p0) << " ) ( " << formatVec3(face.p1)
                     << " ) ( " << formatVec3(face.p2) << " ) " << texture << " [ "
                     << formatVec3(face.uAxis) << " " << formatFloat(face.uOffset) << " ] [ "
                     << formatVec3(face.vAxis) << " " << formatFloat(face.vOffset) << " ] "
                     << formatFloat(face.rotation) << " " << formatFloat(face.uScale) << " "
                     << formatFloat(face.vScale);
                sideLines.push_back(side.str());
            }
            if (sideLines.empty()) {
                continue;
            }

            out << "{\n";
            for (const std::string& side : sideLines) {
                out << side << "\n";
            }
            out << "}\n";
        }
        out << "}\n\n";
    }
    return out.str();
}

bool saveMapFile(const MapDocument& document, const std::filesystem::path& path,
                 std::string& error) {
    std::error_code ec;
    const std::filesystem::path parent = path.parent_path();
    if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            error = "Could not create the destination directory";
            return false;
        }
    }
    const std::string data = saveMapToString(document);
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        error = "Could not write the map file";
        return false;
    }
    output.write(data.data(), static_cast<std::streamsize>(data.size()));
    output.flush();
    if (!output.good()) {
        error = "An error occurred while writing the map file";
        return false;
    }
    error.clear();
    return true;
}

} // namespace px
