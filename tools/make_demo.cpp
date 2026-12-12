#include "map.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using namespace px;

namespace {

void addTexturedBox(MapDocument& document, const Vec3& minimum, const Vec3& maximum,
                    const std::string& texture) {
    Brush brush = makeBoxBrush(minimum, maximum, document.worldEntityId(), texture);
    for (Face& face : brush.faces) {
        resetTextureAlignment(face);
    }
    document.addBrush(std::move(brush), document.worldEntityId());
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path output =
        argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("examples/demo.map");

    MapDocument document;
    document.newDocument();

    addTexturedBox(document, {-512, -512, -16}, {512, 512, 0}, "floor01");

    addTexturedBox(document, {-512, -512, 0}, {-96, -480, 192}, "brick01");
    addTexturedBox(document, {96, -512, 0}, {512, -480, 192}, "brick01");
    addTexturedBox(document, {-512, 480, 0}, {512, 512, 192}, "brick01");
    addTexturedBox(document, {-512, -480, 0}, {-480, 480, 192}, "brick01");
    addTexturedBox(document, {480, -480, 0}, {512, 480, 192}, "brick01");

    addTexturedBox(document, {-384, -384, 0}, {-320, -320, 256}, "concrete01");
    addTexturedBox(document, {320, -384, 0}, {384, -320, 256}, "concrete01");
    addTexturedBox(document, {-384, 320, 0}, {-320, 384, 256}, "concrete01");
    addTexturedBox(document, {320, 320, 0}, {384, 384, 256}, "concrete01");

    addTexturedBox(document, {-192, 448, 0}, {192, 480, 96}, "metal01");
    addTexturedBox(document, {-448, -160, 0}, {-352, 160, 32}, "wood01");

    addTexturedBox(document, {-96, -96, 0}, {-16, -16, 80}, "crate01");
    addTexturedBox(document, {-16, -96, 0}, {64, -16, 80}, "crate01");
    addTexturedBox(document, {-56, -56, 80}, {24, 24, 160}, "crate01");

    Entity player;
    player.id = document.nextEntityId++;
    player.setProperty("classname", "info_player_start");
    player.setProperty("origin", "0 -384 32");
    player.setProperty("angle", "90");
    document.entities.push_back(player);

    Entity light;
    light.id = document.nextEntityId++;
    light.setProperty("classname", "light");
    light.setProperty("origin", "0 0 176");
    light.setProperty("light", "320");
    document.entities.push_back(light);

    std::error_code ec;
    std::filesystem::create_directories(output.parent_path(), ec);
    std::ofstream stream(output, std::ios::binary);
    if (!stream) {
        std::cerr << "Could not write " << output.string() << "\n";
        return 1;
    }
    const std::string text = saveMapToString(document);
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    std::cout << "Wrote " << output.string() << " (" << document.brushes.size()
              << " brushes)\n";
    return 0;
}
