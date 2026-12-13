#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>

#include "Slic3r/Biz/ObjColorMapping.hpp"

using namespace Slic3r;
using Domain::ColorRGB;
using Biz::Algorithms::ColorMatch::ColorMapper;

namespace {

struct TempDir
{
    std::filesystem::path path;
    TempDir()
    {
        path = std::filesystem::temp_directory_path() / ("obj_map_tests_" + std::to_string(std::random_device{}()));
        std::filesystem::create_directories(path);
    }
    ~TempDir() { std::error_code ec; std::filesystem::remove_all(path, ec); }
    std::string write(const std::string& name, const std::string& content) const
    {
        const auto file = path / name;
        std::ofstream(file, std::ios::binary) << content;
        return file.string();
    }
};

// A cube of 10 mm made of six quads, with a color on each corner chosen by the caller.
std::string cube_obj(const std::string& corner_colors_by_x0, const std::string& corner_colors_by_x1)
{
    std::string obj;
    for (int i = 0; i < 8; ++i) {
        const int x = (i == 1 || i == 2 || i == 5 || i == 6) ? 10 : 0;
        const int y = (i == 2 || i == 3 || i == 6 || i == 7) ? 10 : 0;
        const int z = i >= 4 ? 10 : 0;
        obj += "v " + std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(z) + " " +
               (x == 0 ? corner_colors_by_x0 : corner_colors_by_x1) + "\n";
    }
    obj += "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";
    return obj;
}

} // namespace

SCENARIO("Painting an OBJ model from its colors", "[obj][colormatch]")
{
    TempDir dir;
    ColorMapper mapper({{1, ColorRGB::RED()}, {2, ColorRGB::BLUE()}, {5, ColorRGB::WHITE()}});

    GIVEN("a cube painted red at x = 0 and blue at x = 10 with vertex colors")
    {
        auto loaded = Biz::load_obj_with_colors(dir.write("grad.obj", cube_obj("1 0 0", "0 0 1")));
        REQUIRE(loaded.has_value());
        const auto painting = Biz::paint_obj_colors(loaded->mesh, loaded->face_colors, mapper);

        THEN("both extruders are used, and faces that span the gradient are split")
        {
            REQUIRE(painting.leaves_per_extruder.size() == 2);
            REQUIRE(painting.leaves_per_extruder.at(1) > 0);
            REQUIRE(painting.leaves_per_extruder.at(2) > 0);
            // The caps at x = 0 and x = 10 are one color each, the four side faces cross the gradient.
            size_t leaves = 0;
            for (auto& [id, n] : painting.leaves_per_extruder) leaves += n;
            REQUIRE(leaves > 12);
            REQUIRE_FALSE(painting.data.triangles_to_split.empty());
        }
    }
    GIVEN("a cube with a uniform vertex color")
    {
        auto loaded = Biz::load_obj_with_colors(dir.write("uni.obj", cube_obj("1 1 1", "1 1 1")));
        REQUIRE(loaded.has_value());
        const auto painting = Biz::paint_obj_colors(loaded->mesh, loaded->face_colors, mapper);
        THEN("every triangle is painted whole, with the white extruder")
        {
            REQUIRE(painting.leaves_per_extruder.size() == 1);
            REQUIRE(painting.leaves_per_extruder.at(5) == 12);
        }
    }
    GIVEN("a cube with material colors")
    {
        std::string obj = "mtllib m.mtl\n";
        for (int i = 0; i < 8; ++i) {
            const int x = (i == 1 || i == 2 || i == 5 || i == 6) ? 10 : 0;
            const int y = (i == 2 || i == 3 || i == 6 || i == 7) ? 10 : 0;
            const int z = i >= 4 ? 10 : 0;
            obj += "v " + std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(z) + "\n";
        }
        const char* quads[6] = {"f 1 4 3 2\n", "f 5 6 7 8\n", "f 1 2 6 5\n", "f 2 3 7 6\n", "f 3 4 8 7\n", "f 4 1 5 8\n"};
        obj += "usemtl red\n";
        for (int quad = 0; quad < 2; ++quad) obj += quads[quad];
        obj += "usemtl blue\n";
        for (int quad = 2; quad < 6; ++quad) obj += quads[quad];
        dir.write("m.mtl", "newmtl red\nKd 0.95 0.05 0.05\nnewmtl blue\nKd 0.05 0.05 0.95\n");
        auto loaded = Biz::load_obj_with_colors(dir.write("mat.obj", obj));
        REQUIRE(loaded.has_value());
        const auto painting = Biz::paint_obj_colors(loaded->mesh, loaded->face_colors, mapper);
        THEN("each quad is painted with the extruder closest to its material, without splitting")
        {
            REQUIRE(painting.leaves_per_extruder.at(1) == 4);
            REQUIRE(painting.leaves_per_extruder.at(2) == 8);
        }
    }
}
