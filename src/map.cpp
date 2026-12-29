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
#include <map>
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
        if (!tokens_.next(token)) {
            error_ = !tokens_.error().empty() ? tokens_.error()
                                              : "Unexpected end of file in brush";
            return false;
        }
        if (token.text == "patchDef2" || token.text == "patchDef3") {
            if (!parsePatch(token, entityId)) {
                return false;
            }
            return expect("}");
        }
        while (true) {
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
            if (!tokens_.next(token)) {
                error_ = !tokens_.error().empty() ? tokens_.error()
                                                  : "Unexpected end of file in brush";
                return false;
            }
        }
    }

    bool parsePatch(const Token& typeToken, int entityId) {
        Patch patch;
        patch.entityId = entityId;
        patch.patchDef3 = typeToken.text == "patchDef3";
        if (!expect("{")) {
            return false;
        }
        Token textureToken;
        if (!tokens_.next(textureToken)) {
            error_ = !tokens_.error().empty() ? tokens_.error()
                                              : lineError(typeToken.line, "Incomplete patch");
            return false;
        }
        patch.texture = textureToken.text.empty() ? kUnassignedTexture : textureToken.text;
        if (!expect("(")) {
            return false;
        }
        std::vector<float> headerValues;
        for (;;) {
            Token token;
            if (!tokens_.peek(token)) {
                error_ = !tokens_.error().empty() ? tokens_.error()
                                                  : lineError(typeToken.line, "Incomplete patch header");
                return false;
            }
            if (token.text == ")") {
                tokens_.next(token);
                break;
            }
            float value = 0.0f;
            if (!readNumber(value, "patch header value")) {
                return false;
            }
            headerValues.push_back(value);
        }
        if (headerValues.size() < 5) {
            error_ = lineError(typeToken.line, "Patch header needs width and height");
            return false;
        }
        patch.width = std::max(1, static_cast<int>(std::lround(headerValues[0])));
        patch.height = std::max(1, static_cast<int>(std::lround(headerValues[1])));
        if (headerValues.size() >= 7) {
            patch.subdivX = std::max(0, static_cast<int>(std::lround(headerValues[5])));
            patch.subdivY = std::max(0, static_cast<int>(std::lround(headerValues[6])));
        }
        if (patch.width > 65 || patch.height > 65) {
            error_ = lineError(typeToken.line, "Patch dimensions are too large");
            return false;
        }
        if (!expect("(")) {
            return false;
        }
        patch.points.assign(static_cast<size_t>(patch.height),
                            std::vector<PatchControlPoint>(static_cast<size_t>(patch.width)));
        for (int row = 0; row < patch.height; ++row) {
            if (!expect("(")) {
                return false;
            }
            for (int col = 0; col < patch.width; ++col) {
                if (!expect("(")) {
                    return false;
                }
                PatchControlPoint& point =
                    patch.points[static_cast<size_t>(row)][static_cast<size_t>(col)];
                if (!readNumber(point.position.x, "patch X") ||
                    !readNumber(point.position.y, "patch Y") ||
                    !readNumber(point.position.z, "patch Z") ||
                    !readNumber(point.u, "patch U") || !readNumber(point.v, "patch V")) {
                    return false;
                }
                if (!expect(")")) {
                    return false;
                }
            }
            if (!expect(")")) {
                return false;
            }
        }
        if (!expect(")") || !expect("}")) {
            return false;
        }
        rebuildPatch(patch);
        patch.id = document_.nextPatchId++;
        document_.patches.push_back(std::move(patch));
        return true;
    }

    bool parseDispinfoKeyValues(std::map<std::string, std::string>& values,
                                const std::string& prefix, bool topLevel) {
        Token token;
        while (tokens_.next(token)) {
            if (token.text == "}") {
                return true;
            }
            const std::string key = lowerAscii(token.text);
            Token value;
            if (!tokens_.next(value)) {
                error_ = !tokens_.error().empty() ? tokens_.error()
                                                  : lineError(token.line, "Missing dispinfo value");
                return false;
            }
            if (value.text == "{") {
                if (!parseDispinfoKeyValues(values, prefix + key + ".", false)) {
                    return false;
                }
                continue;
            }
            values[prefix + key] = value.text;
        }
        error_ = !tokens_.error().empty() ? tokens_.error()
                                          : "Unexpected end of file in dispinfo";
        return false;
    }

    static std::vector<float> parseFloatList(std::string_view text) {
        std::vector<float> values;
        const char* begin = text.data();
        const char* end = begin + text.size();
        const char* cursor = begin;
        while (cursor < end) {
            while (cursor < end &&
                   (std::isspace(static_cast<unsigned char>(*cursor)) || *cursor == '[' ||
                    *cursor == ']' || *cursor == ',')) {
                ++cursor;
            }
            if (cursor >= end) {
                break;
            }
            char* parsedEnd = nullptr;
            const float parsed = std::strtof(cursor, &parsedEnd);
            if (parsedEnd == cursor) {
                ++cursor;
                continue;
            }
            if (std::isfinite(parsed)) {
                values.push_back(parsed);
            }
            cursor = parsedEnd;
        }
        return values;
    }

    bool parseDispinfo(Face& face) {
        if (!expect("{")) {
            return false;
        }
        std::map<std::string, std::string> values;
        if (!parseDispinfoKeyValues(values, "", true)) {
            return false;
        }
        Displacement displacement;
        displacement.enabled = true;
        displacement.power = 2;
        for (const auto& [key, value] : values) {
            if (key == "power") {
                displacement.power = std::clamp(std::atoi(value.c_str()), 1, 4);
            } else if (key == "flags") {
                displacement.flags = std::atoi(value.c_str());
            } else if (key == "elevation") {
                displacement.elevation = static_cast<float>(std::atof(value.c_str()));
            } else if (key == "subdiv") {
                displacement.subdiv = std::atoi(value.c_str());
            } else if (key == "startposition") {
                const std::vector<float> list = parseFloatList(value);
                if (list.size() >= 3) {
                    displacement.startPosition = {list[0], list[1], list[2]};
                    displacement.hasStartPosition = true;
                }
            }
        }
        const int size = displacement.gridSize();
        const int cellCount = size * size;
        displacement.normals.assign(static_cast<size_t>(cellCount), face.normal);
        displacement.distances.assign(static_cast<size_t>(cellCount), 0.0f);
        displacement.alphas.assign(static_cast<size_t>(cellCount), 1.0f);
        displacement.triangleTags.assign(static_cast<size_t>(cellCount * 2), 0);
        for (const auto& [key, value] : values) {
            auto fillRow = [&](const std::string& prefix, auto&& apply) {
                if (key.rfind(prefix, 0) != 0) {
                    return false;
                }
                const int row = std::atoi(key.c_str() + prefix.size());
                if (row < 0 || row >= size) {
                    return true;
                }
                const std::vector<float> list = parseFloatList(value);
                apply(row, list);
                return true;
            };
            if (fillRow("normals.row", [&](int row, const std::vector<float>& list) {
                    for (int col = 0; col < size && col * 3 + 2 < static_cast<int>(list.size());
                         ++col) {
                        displacement.normals[static_cast<size_t>(row * size + col)] = {
                            list[static_cast<size_t>(col * 3)],
                            list[static_cast<size_t>(col * 3 + 1)],
                            list[static_cast<size_t>(col * 3 + 2)]};
                    }
                })) {
                continue;
            }
            if (fillRow("distances.row", [&](int row, const std::vector<float>& list) {
                    for (int col = 0; col < size && col < static_cast<int>(list.size()); ++col) {
                        displacement.distances[static_cast<size_t>(row * size + col)] =
                            list[static_cast<size_t>(col)];
                    }
                })) {
                continue;
            }
            if (fillRow("alphas.row", [&](int row, const std::vector<float>& list) {
                    for (int col = 0; col < size && col < static_cast<int>(list.size()); ++col) {
                        displacement.alphas[static_cast<size_t>(row * size + col)] =
                            list[static_cast<size_t>(col)];
                    }
                })) {
                continue;
            }
            if (fillRow("triangle_tags.row", [&](int row, const std::vector<float>& list) {
                    const int rowWidth = (size - 1) * 2;
                    for (int col = 0; col < rowWidth && col < static_cast<int>(list.size());
                         ++col) {
                        const int index = row * rowWidth + col;
                        if (index < static_cast<int>(displacement.triangleTags.size())) {
                            displacement.triangleTags[static_cast<size_t>(index)] =
                                static_cast<int>(list[static_cast<size_t>(col)]);
                        }
                    }
                })) {
                continue;
            }
            if (key.rfind("normals.", 0) == 0 || key.rfind("distances.", 0) == 0 ||
                key.rfind("alphas.", 0) == 0 || key.rfind("triangle_tags.", 0) == 0 ||
                key == "power" || key == "flags" || key == "elevation" || key == "subdiv" ||
                key == "startposition") {
                continue;
            }
            displacement.extraRows.emplace_back(key, value);
        }
        face.displacement = std::move(displacement);
        if (face.displacement.power != 2) {
            face.displacement.ensureGrids();
        }
        return true;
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

        // A displacement block can follow the side in Valve-style maps.
        {
            Token peeked;
            if (tokens_.peek(peeked) && lowerAscii(peeked.text) == "dispinfo") {
                Token keyword;
                tokens_.next(keyword);
                if (!parseDispinfo(face)) {
                    return false;
                }
            }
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
            if (lowerAscii(extra.text) == "dispinfo") {
                Token keyword;
                tokens_.next(keyword);
                if (!parseDispinfo(face)) {
                    return false;
                }
                continue;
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

bool entityPivot(const MapDocument& document, const Entity& entity, Vec3& out) {
    if (parseEntityOrigin(entity, out)) {
        return true;
    }
    if (document.entityHasBrushes(entity.id) || document.entityHasPatches(entity.id)) {
        const AABB bounds = document.entityBounds(entity.id);
        if (bounds.valid()) {
            out = bounds.center();
            return true;
        }
    }
    return false;
}

void translateEntity(MapDocument& document, int entityId, const Vec3& offset) {
    Entity* entity = document.entityById(entityId);
    if (entity == nullptr) {
        return;
    }
    Vec3 pivot;
    const bool hasPivot = entityPivot(document, *entity, pivot);
    const bool hasGeometry =
        document.entityHasBrushes(entityId) || document.entityHasPatches(entityId);
    if (hasPivot || hasGeometry) {
        setEntityOrigin(*entity, pivot + offset);
    }
    for (Brush& brush : document.brushes) {
        if (brush.entityId == entityId) {
            translateBrush(brush, offset);
        }
    }
    for (Patch& patch : document.patches) {
        if (patch.entityId == entityId) {
            translatePatch(patch, offset);
        }
    }
}

void rotateEntity(MapDocument& document, int entityId, const Vec3& center, const Vec3& axis,
                  float degrees) {
    Entity* entity = document.entityById(entityId);
    if (entity == nullptr) {
        return;
    }
    const Vec3 direction = normalize(axis);
    if (lengthSquared(direction) < 1e-8f || std::fabs(degrees) < 1e-6f) {
        return;
    }
    const float angle = radians(degrees);
    Vec3 pivot;
    const bool hasPivot = entityPivot(document, *entity, pivot);
    const bool hasGeometry =
        document.entityHasBrushes(entityId) || document.entityHasPatches(entityId);
    if (hasPivot || hasGeometry) {
        setEntityOrigin(*entity,
                        rotatePointAroundAxis(pivot, center, direction, angle));
    }
    for (Brush& brush : document.brushes) {
        if (brush.entityId == entityId) {
            rotateBrush(brush, center, direction, degrees);
        }
    }
    for (Patch& patch : document.patches) {
        if (patch.entityId == entityId) {
            rotatePatch(patch, center, direction, degrees);
        }
    }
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

void Displacement::ensureGrids() {
    const int size = gridSize();
    const size_t count = static_cast<size_t>(size * size);
    if (normals.size() != count) {
        normals.resize(count, Vec3{0.0f, 0.0f, 1.0f});
        distances.resize(count, 0.0f);
        alphas.resize(count, 1.0f);
    }
    if (alphas.size() != count) {
        alphas.resize(count, 1.0f);
    }
    if (triangleTags.size() < count * 2) {
        triangleTags.resize(count * 2, 0);
    }
    gridPoints.resize(count);
    gridUVs.resize(count);
}

void Displacement::resetFlat(const Face& face) {
    ensureGrids();
    const int size = gridSize();
    const size_t count = static_cast<size_t>(size * size);
    const Vec3 normal = lengthSquared(face.normal) > 1e-8f ? normalize(face.normal)
                                                           : Vec3{0.0f, 0.0f, 1.0f};
    normals.assign(count, normal);
    distances.assign(count, 0.0f);
    alphas.assign(count, 1.0f);
    triangleTags.assign(count * 2, 0);
    if (!face.polygon.empty()) {
        startPosition = face.polygon.front();
        hasStartPosition = true;
    } else {
        startPosition = face.p0;
        hasStartPosition = true;
    }
    extraRows.clear();
    rebuild(face);
}

bool Displacement::rebuild(const Face& face) {
    if (!enabled) {
        gridPoints.clear();
        gridUVs.clear();
        triangleIndices.clear();
        bounds = AABB{};
        return false;
    }
    ensureGrids();
    const int size = gridSize();
    const size_t count = static_cast<size_t>(size * size);
    if (face.polygon.size() < 3) {
        gridPoints.clear();
        gridUVs.clear();
        triangleIndices.clear();
        bounds = AABB{};
        return false;
    }

    std::vector<Vec3> poly = face.polygon;
    sortPolygon(poly, face.normal);
    size_t startIndex = 0;
    if (hasStartPosition) {
        float bestDistance = std::numeric_limits<float>::max();
        for (size_t i = 0; i < poly.size(); ++i) {
            const float d = lengthSquared(poly[i] - startPosition);
            if (d < bestDistance) {
                bestDistance = d;
                startIndex = i;
            }
        }
    }
    std::vector<Vec3> corners(4);
    if (poly.size() == 4) {
        for (size_t i = 0; i < 4; ++i) {
            corners[i] = poly[(startIndex + i) % 4];
        }
    } else {
        corners[0] = poly[startIndex % poly.size()];
        corners[1] = poly[(startIndex + 1) % poly.size()];
        corners[2] = poly[(startIndex + 2) % poly.size()];
        corners[3] = poly[(startIndex + 3) % poly.size()];
    }

    gridPoints.resize(count);
    gridUVs.resize(count);
    bounds = AABB{};
    const Vec3 normalizedFallback = lengthSquared(face.normal) > 1e-8f
                                        ? normalize(face.normal)
                                        : Vec3{0.0f, 0.0f, 1.0f};
    for (int row = 0; row < size; ++row) {
        const float v = static_cast<float>(row) / static_cast<float>(size - 1);
        for (int col = 0; col < size; ++col) {
            const float u = static_cast<float>(col) / static_cast<float>(size - 1);
            const Vec3 base =
                corners[0] * ((1.0f - u) * (1.0f - v)) + corners[1] * (u * (1.0f - v)) +
                corners[2] * (u * v) + corners[3] * ((1.0f - u) * v);
            const size_t index = static_cast<size_t>(row * size + col);
            Vec3 normal = normals[index];
            if (lengthSquared(normal) < 1e-8f || !isFinite(normal)) {
                normal = normalizedFallback;
            } else {
                normal = normalize(normal);
            }
            const float distance = distances[index];
            const Vec3 point = base + normal * distance;
            gridPoints[index] = point;
            gridUVs[index] = face.textureCoord(base, 1, 1);
            bounds.expand(point);
        }
    }

    triangleIndices.clear();
    triangleIndices.reserve(static_cast<size_t>((size - 1) * (size - 1) * 6));
    for (int row = 0; row + 1 < size; ++row) {
        for (int col = 0; col + 1 < size; ++col) {
            const int a = row * size + col;
            const int b = (row + 1) * size + col;
            const int c = row * size + (col + 1);
            const int d = (row + 1) * size + (col + 1);
            auto addTriangle = [&](int i0, int i1, int i2) {
                const Vec3 normal =
                    cross(gridPoints[static_cast<size_t>(i1)] - gridPoints[static_cast<size_t>(i0)],
                          gridPoints[static_cast<size_t>(i2)] - gridPoints[static_cast<size_t>(i0)]);
                if (dot(normal, face.normal) < 0.0f) {
                    std::swap(i1, i2);
                }
                triangleIndices.push_back(i0);
                triangleIndices.push_back(i1);
                triangleIndices.push_back(i2);
            };
            addTriangle(a, b, c);
            addTriangle(c, b, d);
        }
    }
    return bounds.valid();
}

void Displacement::translate(const Vec3& offset) {
    if (hasStartPosition) {
        startPosition += offset;
    }
    for (Vec3& point : gridPoints) {
        point += offset;
    }
    if (bounds.valid()) {
        bounds.minimum += offset;
        bounds.maximum += offset;
    }
}

void Displacement::rotate(const Vec3& center, const Vec3& axis, float angleRadians,
                          const Vec3& previousNormal, const Vec3& newNormal) {
    const Vec3 direction = normalize(axis);
    if (lengthSquared(direction) < 1e-8f) {
        return;
    }
    if (hasStartPosition) {
        startPosition = rotatePointAroundAxis(startPosition, center, direction, angleRadians);
    }
    for (Vec3& point : gridPoints) {
        point = rotatePointAroundAxis(point, center, direction, angleRadians);
    }
    for (Vec3& normal : normals) {
        if (lengthSquared(normal) < 1e-8f) {
            normal = newNormal;
        } else {
            normal = rotateVectorAroundAxis(normal, direction, angleRadians);
        }
    }
    bounds = AABB{};
    for (const Vec3& point : gridPoints) {
        bounds.expand(point);
    }
    (void)previousNormal;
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

    // Clip a large quad on every side against the remaining half-spaces. This
    // also produces usable polygons for open/invalid brushes and avoids relying
    // on triple-plane intersections (which miss sides on degenerate brushes).
    constexpr float kClipExtent = 16384.0f;
    bool allFacesValid = !brush.faces.empty();
    size_t polygonCount = 0;
    for (size_t i = 0; i < brush.faces.size(); ++i) {
        Face& face = brush.faces[i];
        if (!planes[i].valid) {
            allFacesValid = false;
            continue;
        }
        const Vec3 normal = normalize(face.normal);
        Vec3 helper{0.0f, 0.0f, 1.0f};
        if (std::fabs(normal.z) > 0.95f) {
            helper = Vec3{0.0f, 1.0f, 0.0f};
        }
        const Vec3 u = normalize(cross(helper, normal));
        const Vec3 v = cross(normal, u);
        const Vec3 center = normal * face.dist;
        std::vector<Vec3> polygon = {
            center - u * kClipExtent - v * kClipExtent,
            center + u * kClipExtent - v * kClipExtent,
            center + u * kClipExtent + v * kClipExtent,
            center - u * kClipExtent + v * kClipExtent,
        };
        for (size_t j = 0; j < planes.size() && !polygon.empty(); ++j) {
            if (i == j || !planes[j].valid) {
                continue;
            }
            const Plane& clip = planes[j].plane;
            std::vector<Vec3> clipped;
            clipped.reserve(polygon.size() + 2);
            const size_t count = polygon.size();
            for (size_t k = 0; k < count; ++k) {
                const Vec3& a = polygon[k];
                const Vec3& b = polygon[(k + 1) % count];
                const float da = dot(clip.normal, a) - clip.dist;
                const float db = dot(clip.normal, b) - clip.dist;
                const bool aInside = da <= kGeometryEpsilon;
                const bool bInside = db <= kGeometryEpsilon;
                if (aInside) {
                    appendUniquePolygonPoint(clipped, a);
                }
                if (aInside != bInside) {
                    const float denominator = da - db;
                    if (std::fabs(denominator) > 1e-8f) {
                        const float t = da / denominator;
                        appendUniquePolygonPoint(clipped, a + (b - a) * t);
                    }
                }
            }
            polygon = std::move(clipped);
        }
        if (polygon.size() >= 3) {
            sortPolygon(polygon, face.normal);
            face.polygon = polygon;
            ++polygonCount;
            for (const Vec3& vertex : polygon) {
                brush.bounds.expand(vertex);
            }
            if (face.displacement.enabled) {
                if (face.displacement.rebuild(face) && face.displacement.bounds.valid()) {
                    brush.bounds.expand(face.displacement.bounds.minimum);
                    brush.bounds.expand(face.displacement.bounds.maximum);
                }
            }
        } else {
            allFacesValid = false;
            // Keep a fallback triangle for otherwise unbuildable faces so
            // invalid brushes still have something to pick and render.
            if (face.planeValid &&
                lengthSquared(cross(face.p1 - face.p0, face.p2 - face.p0)) > 1e-8f) {
                face.polygon = {face.p0, face.p1, face.p2};
                sortPolygon(face.polygon, face.normal);
                ++polygonCount;
                for (const Vec3& vertex : face.polygon) {
                    brush.bounds.expand(vertex);
                }
            }
        }
    }

    if (polygonCount == 0) {
        return false;
    }
    brush.valid = allFacesValid && polygonCount == brush.faces.size();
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
        if (face.displacement.enabled) {
            face.displacement.translate(offset);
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
        const Vec3 previousNormal = face.normal;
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
        if (face.displacement.enabled) {
            face.displacement.rotate(center, direction, angle, previousNormal, face.normal);
        }
    }
    rebuildBrush(brush);
}

namespace {

struct BezierPoint {
    Vec3 position;
    float u = 0.0f;
    float v = 0.0f;
};

BezierPoint lerpBezierPoint(const BezierPoint& a, const BezierPoint& b, float t) {
    BezierPoint result;
    result.position = a.position + (b.position - a.position) * t;
    result.u = a.u + (b.u - a.u) * t;
    result.v = a.v + (b.v - a.v) * t;
    return result;
}

BezierPoint evaluateBezier(std::vector<BezierPoint> points, float t) {
    if (points.empty()) {
        return {};
    }
    while (points.size() > 1) {
        for (size_t i = 0; i + 1 < points.size(); ++i) {
            points[i] = lerpBezierPoint(points[i], points[i + 1], t);
        }
        points.pop_back();
    }
    return points.front();
}

} // namespace

bool rebuildPatch(Patch& patch) {
    patch.valid = false;
    patch.bounds = AABB{};
    patch.vertices.clear();
    patch.uvs.clear();
    patch.triangleIndices.clear();
    patch.tessCols = 0;
    patch.tessRows = 0;
    if (patch.width < 2 || patch.height < 2 ||
        static_cast<int>(patch.points.size()) != patch.height) {
        return false;
    }
    for (const auto& row : patch.points) {
        if (static_cast<int>(row.size()) != patch.width) {
            return false;
        }
    }

    const int segmentsU = patch.patchDef3 && patch.subdivX > 0
                              ? std::max(1, patch.subdivX)
                              : std::max(1, (patch.width - 1) * 2);
    const int segmentsV = patch.patchDef3 && patch.subdivY > 0
                              ? std::max(1, patch.subdivY)
                              : std::max(1, (patch.height - 1) * 2);
    patch.tessCols = segmentsU + 1;
    patch.tessRows = segmentsV + 1;
    patch.vertices.reserve(static_cast<size_t>(patch.tessCols * patch.tessRows));
    patch.uvs.reserve(static_cast<size_t>(patch.tessCols * patch.tessRows));
    for (int rowIndex = 0; rowIndex < patch.tessRows; ++rowIndex) {
        const float tV = static_cast<float>(rowIndex) /
                         static_cast<float>(std::max(1, patch.tessRows - 1));
        for (int colIndex = 0; colIndex < patch.tessCols; ++colIndex) {
            const float tU = static_cast<float>(colIndex) /
                             static_cast<float>(std::max(1, patch.tessCols - 1));
            std::vector<BezierPoint> column;
            column.reserve(static_cast<size_t>(patch.height));
            for (int controlRow = 0; controlRow < patch.height; ++controlRow) {
                std::vector<BezierPoint> bezierRow;
                bezierRow.reserve(static_cast<size_t>(patch.width));
                for (int controlCol = 0; controlCol < patch.width; ++controlCol) {
                    const PatchControlPoint& control =
                        patch.points[static_cast<size_t>(controlRow)]
                                    [static_cast<size_t>(controlCol)];
                    bezierRow.push_back({control.position, control.u, control.v});
                }
                column.push_back(evaluateBezier(std::move(bezierRow), tU));
            }
            const BezierPoint point = evaluateBezier(std::move(column), tV);
            if (!isFinite(point.position)) {
                return false;
            }
            patch.vertices.push_back(point.position);
            patch.uvs.emplace_back(point.u, point.v);
            patch.bounds.expand(point.position);
        }
    }

    patch.triangleIndices.reserve(
        static_cast<size_t>((patch.tessCols - 1) * (patch.tessRows - 1) * 6));
    for (int rowIndex = 0; rowIndex + 1 < patch.tessRows; ++rowIndex) {
        for (int colIndex = 0; colIndex + 1 < patch.tessCols; ++colIndex) {
            const int a = rowIndex * patch.tessCols + colIndex;
            const int b = a + patch.tessCols;
            const int c = a + 1;
            const int d = b + 1;
            patch.triangleIndices.push_back(a);
            patch.triangleIndices.push_back(b);
            patch.triangleIndices.push_back(c);
            patch.triangleIndices.push_back(c);
            patch.triangleIndices.push_back(b);
            patch.triangleIndices.push_back(d);
        }
    }
    patch.valid = patch.bounds.valid() && !patch.triangleIndices.empty();
    return patch.valid;
}

void translatePatch(Patch& patch, const Vec3& offset) {
    for (auto& row : patch.points) {
        for (PatchControlPoint& point : row) {
            point.position += offset;
        }
    }
    for (Vec3& vertex : patch.vertices) {
        vertex += offset;
    }
    if (patch.bounds.valid()) {
        patch.bounds.minimum += offset;
        patch.bounds.maximum += offset;
    }
}

void rotatePatch(Patch& patch, const Vec3& center, const Vec3& axis, float degrees) {
    const Vec3 direction = normalize(axis);
    if (lengthSquared(direction) < 1e-8f || std::fabs(degrees) < 1e-6f) {
        return;
    }
    const float angle = radians(degrees);
    for (auto& row : patch.points) {
        for (PatchControlPoint& point : row) {
            point.position = rotatePointAroundAxis(point.position, center, direction, angle);
        }
    }
    rebuildPatch(patch);
}

void makeFaceDisplacement(Face& face, int power) {
    face.displacement.enabled = true;
    face.displacement.power = std::clamp(power, 1, 4);
    face.displacement.resetFlat(face);
}

void removeFaceDisplacement(Face& face) {
    face.displacement = Displacement{};
}

void offsetFaceDisplacement(Face& face, float delta) {
    if (!face.displacement.enabled) {
        return;
    }
    face.displacement.ensureGrids();
    for (float& distance : face.displacement.distances) {
        distance += delta;
    }
    face.displacement.elevation += delta;
    face.displacement.rebuild(face);
}

void scaleFaceDisplacement(Face& face, float scale) {
    if (!face.displacement.enabled) {
        return;
    }
    face.displacement.ensureGrids();
    for (float& distance : face.displacement.distances) {
        distance *= scale;
    }
    face.displacement.rebuild(face);
}

void fitPatchTexture(Patch& patch, int textureWidth, int textureHeight) {
    if (patch.points.empty()) {
        return;
    }
    const float width = static_cast<float>(std::max(textureWidth, 1));
    const float height = static_cast<float>(std::max(textureHeight, 1));
    float minU = std::numeric_limits<float>::max();
    float maxU = std::numeric_limits<float>::lowest();
    float minV = std::numeric_limits<float>::max();
    float maxV = std::numeric_limits<float>::lowest();
    for (const auto& row : patch.points) {
        for (const PatchControlPoint& point : row) {
            minU = std::min(minU, point.u);
            maxU = std::max(maxU, point.u);
            minV = std::min(minV, point.v);
            maxV = std::max(maxV, point.v);
        }
    }
    const float rangeU = maxU - minU;
    const float rangeV = maxV - minV;
    for (size_t row = 0; row < patch.points.size(); ++row) {
        for (size_t col = 0; col < patch.points[row].size(); ++col) {
            PatchControlPoint& point = patch.points[row][col];
            if (rangeU > 1e-4f) {
                point.u = (point.u - minU) / rangeU * width;
            } else if (patch.width > 1) {
                point.u = static_cast<float>(col) / static_cast<float>(patch.width - 1) * width;
            }
            if (rangeV > 1e-4f) {
                point.v = (point.v - minV) / rangeV * height;
            } else if (patch.height > 1) {
                point.v = static_cast<float>(row) / static_cast<float>(patch.height - 1) * height;
            }
        }
    }
    rebuildPatch(patch);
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
    auto appendPoint = [&](const Vec3& vertex) {
        const Vec2 point{vertex.x, vertex.y};
        for (const Vec2& existing : points) {
            if (std::fabs(existing.x - point.x) < 0.001f &&
                std::fabs(existing.y - point.y) < 0.001f) {
                return;
            }
        }
        points.push_back(point);
    };
    for (const Face& face : brush.faces) {
        for (const Vec3& vertex : face.polygon) {
            appendPoint(vertex);
        }
        if (face.displacement.enabled) {
            for (const Vec3& vertex : face.displacement.gridPoints) {
                appendPoint(vertex);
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
    auto pointInTriangleXy = [&](const Vec3& a, const Vec3& b, const Vec3& c) {
        const Vec2 pa{a.x, a.y};
        const Vec2 pb{b.x, b.y};
        const Vec2 pc{c.x, c.y};
        return pointInTriangle2D(point, pa, pb, pc);
    };
    bool hadUsableFace = false;
    for (const Face& face : brush.faces) {
        if (face.displacement.enabled && face.displacement.triangleIndices.size() >= 3) {
            const auto& points = face.displacement.gridPoints;
            const auto& indices = face.displacement.triangleIndices;
            bool flatTriangle = false;
            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                const size_t ia = static_cast<size_t>(indices[i]);
                const size_t ib = static_cast<size_t>(indices[i + 1]);
                const size_t ic = static_cast<size_t>(indices[i + 2]);
                if (ia >= points.size() || ib >= points.size() || ic >= points.size()) {
                    continue;
                }
                const float area = std::fabs(cross(Vec2{points[ib].x - points[ia].x,
                                                        points[ib].y - points[ia].y},
                                                   Vec2{points[ic].x - points[ia].x,
                                                        points[ic].y - points[ia].y}));
                if (area > 1e-4f) {
                    flatTriangle = true;
                    if (pointInTriangleXy(points[ia], points[ib], points[ic])) {
                        return true;
                    }
                }
            }
            if (flatTriangle) {
                hadUsableFace = true;
            }
        }
        if (face.polygon.size() >= 3) {
            const std::vector<int> indices = triangulatePolygon(face.polygon, face.normal);
            bool flatTriangle = false;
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
                const Vec3& a = face.polygon[static_cast<size_t>(ia)];
                const Vec3& b = face.polygon[static_cast<size_t>(ib)];
                const Vec3& c = face.polygon[static_cast<size_t>(ic)];
                const float area =
                    std::fabs(cross(Vec2{b.x - a.x, b.y - a.y}, Vec2{c.x - a.x, c.y - a.y}));
                if (area > 1e-4f) {
                    flatTriangle = true;
                    if (pointInTriangleXy(a, b, c)) {
                        return true;
                    }
                }
            }
            if (flatTriangle) {
                hadUsableFace = true;
            }
        }
    }
    if (hadUsableFace) {
        return false;
    }
    // Open or broken brushes can consist only of vertical walls; fall back to
    // the footprint hull so they are still pickable in the Top view.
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
    patches.clear();
    nextBrushId = 1;
    nextPatchId = 1;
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

Patch* MapDocument::patchById(int id) {
    for (Patch& patch : patches) {
        if (patch.id == id) {
            return &patch;
        }
    }
    return nullptr;
}

const Patch* MapDocument::patchById(int id) const {
    for (const Patch& patch : patches) {
        if (patch.id == id) {
            return &patch;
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

Patch* MapDocument::duplicatePatch(int id, Vec3 offset) {
    const Patch* source = patchById(id);
    if (source == nullptr) {
        return nullptr;
    }
    Patch copy = *source;
    copy.id = nextPatchId++;
    translatePatch(copy, offset);
    patches.push_back(std::move(copy));
    return &patches.back();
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

Patch& MapDocument::addPatch(Patch patch, int entityId) {
    if (entityId <= 0) {
        entityId = worldEntityId();
    }
    patch.entityId = entityId;
    patch.id = nextPatchId++;
    if (!patch.valid) {
        rebuildPatch(patch);
    }
    patches.push_back(std::move(patch));
    return patches.back();
}

bool MapDocument::removePatch(int id) {
    const auto it = std::find_if(patches.begin(), patches.end(),
                                 [id](const Patch& patch) { return patch.id == id; });
    if (it == patches.end()) {
        return false;
    }
    patches.erase(it);
    return true;
}

bool MapDocument::entityHasBrushes(int entityId) const {
    return std::any_of(brushes.begin(), brushes.end(),
                       [entityId](const Brush& brush) { return brush.entityId == entityId; });
}

bool MapDocument::entityHasPatches(int entityId) const {
    return std::any_of(patches.begin(), patches.end(),
                       [entityId](const Patch& patch) { return patch.entityId == entityId; });
}

AABB MapDocument::entityBounds(int entityId) const {
    AABB bounds;
    for (const Brush& brush : brushes) {
        if (brush.entityId == entityId && brush.bounds.valid()) {
            bounds.expand(brush.bounds.minimum);
            bounds.expand(brush.bounds.maximum);
        }
    }
    for (const Patch& patch : patches) {
        if (patch.entityId == entityId && patch.bounds.valid()) {
            bounds.expand(patch.bounds.minimum);
            bounds.expand(patch.bounds.maximum);
        }
    }
    return bounds;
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
    patches.erase(std::remove_if(patches.begin(), patches.end(),
                                 [id](const Patch& patch) { return patch.entityId == id; }),
                  patches.end());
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
                if (face.displacement.enabled) {
                    const Displacement& disp = face.displacement;
                    const int size = disp.gridSize();
                    side << "\ndispinfo\n{\n";
                    side << "\"power\" \"" << disp.power << "\"\n";
                    side << "\"startposition\" \"[" << formatVec3(disp.startPosition) << "]\"\n";
                    side << "\"flags\" \"" << disp.flags << "\"\n";
                    side << "\"elevation\" \"" << formatFloat(disp.elevation) << "\"\n";
                    side << "\"subdiv\" \"" << disp.subdiv << "\"\n";
                    auto writeRows = [&](const char* block, auto&& appendValue) {
                        side << block << "\n{\n";
                        for (int row = 0; row < size; ++row) {
                            side << "\"row" << row << "\" \"";
                            for (int col = 0; col < size; ++col) {
                                const size_t index = static_cast<size_t>(row * size + col);
                                if (col > 0) {
                                    side << ' ';
                                }
                                appendValue(index, side);
                            }
                            side << "\"\n";
                        }
                        side << "}\n";
                    };
                    if (disp.normals.size() >= static_cast<size_t>(size * size)) {
                        writeRows("normals", [&](size_t index, std::ostream& os) {
                            const Vec3& normal = disp.normals[index];
                            os << formatFloat(normal.x) << ' ' << formatFloat(normal.y) << ' '
                               << formatFloat(normal.z);
                        });
                    }
                    if (disp.distances.size() >= static_cast<size_t>(size * size)) {
                        writeRows("distances", [&](size_t index, std::ostream& os) {
                            os << formatFloat(disp.distances[index]);
                        });
                    }
                    if (disp.alphas.size() >= static_cast<size_t>(size * size)) {
                        writeRows("alphas", [&](size_t index, std::ostream& os) {
                            os << formatFloat(disp.alphas[index]);
                        });
                    }
                    if (!disp.triangleTags.empty()) {
                        const int rowWidth = (size - 1) * 2;
                        side << "triangle_tags\n{\n";
                        for (int row = 0; row + 1 < size; ++row) {
                            side << "\"row" << row << "\" \"";
                            for (int col = 0; col < rowWidth; ++col) {
                                const size_t index = static_cast<size_t>(row * rowWidth + col);
                                if (col > 0) {
                                    side << ' ';
                                }
                                side << (index < disp.triangleTags.size()
                                             ? disp.triangleTags[index]
                                             : 0);
                            }
                            side << "\"\n";
                        }
                        side << "}\n";
                    }
                    for (const auto& [key, value] : disp.extraRows) {
                        side << '"' << sanitizePropertyValue(key) << "\" \""
                             << sanitizePropertyValue(value) << "\"\n";
                    }
                    side << "}";
                }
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
        for (const Patch& patch : document.patches) {
            if (patch.entityId != entity->id) {
                continue;
            }
            out << "{\n";
            out << (patch.patchDef3 ? "patchDef3\n" : "patchDef2\n");
            out << "{\n";
            out << sanitizeTextureName(patch.texture.empty() ? kUnassignedTexture : patch.texture)
                << "\n";
            out << "( " << patch.width << " " << patch.height << " 0 0 0";
            if (patch.patchDef3) {
                out << " " << patch.subdivX << " " << patch.subdivY;
            }
            out << " )\n(\n";
            for (const auto& row : patch.points) {
                out << "( ";
                for (const PatchControlPoint& point : row) {
                    out << "( " << formatVec3(point.position) << " " << formatFloat(point.u)
                        << " " << formatFloat(point.v) << " ) ";
                }
                out << ")\n";
            }
            out << ")\n}\n}\n";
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
