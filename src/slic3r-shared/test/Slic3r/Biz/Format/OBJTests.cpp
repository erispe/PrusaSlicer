#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <sstream>
#include <string>

#include "Slic3r/Biz/Format/OBJ.hpp"
#include "Slic3r/Biz/Format/objparser.hpp"

using namespace Slic3r;

namespace {

// Color of one corner of a face, by default the one painting would use.
Biz::ObjRgb8 corner(const Biz::ObjFaceColor& face, int k, std::optional<Biz::ObjColorSource> source = std::nullopt)
{
    return (*face.corners(source))[k];
}

// Unit cube made of six quads; quad i becomes triangles 2i and 2i + 1.
const char* CUBE_GEOMETRY =
    "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 0 0 1\nv 1 0 1\nv 1 1 1\nv 0 1 1\n";

const char* CUBE_FACES_BY_QUAD[6] = {
    "f 1 4 3 2\n", "f 5 6 7 8\n", "f 1 2 6 5\n", "f 2 3 7 6\n", "f 3 4 8 7\n", "f 4 1 5 8\n",
};

struct TempDir
{
    std::filesystem::path path;

    TempDir()
    {
        path = std::filesystem::temp_directory_path() /
               ("obj_tests_" + std::to_string(std::random_device{}()));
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

} // namespace

SCENARIO("Parsing a .mtl file", "[obj][mtl]")
{
    GIVEN("a library with several materials")
    {
        std::istringstream in(
            "# comment\n"
            "newmtl red\n"
            "Ka 0 0 0\n"
            "Kd 1.0 0.0 0.0\n"
            "newmtl gray\r\n"
            "Kd 0.5\r\n"
            "newmtl textured\n"
            "Kd 1 1 1\n"
            "map_Kd -s 1 1 1 wood.png\n"
            "newmtl no_kd\n"
            "Ks 1 1 1\n");
        ObjParser::MtlData mats;
        REQUIRE(ObjParser::mtlparse(in, mats));

        THEN("diffuse colors are read")
        {
            REQUIRE(mats.size() == 4);
            REQUIRE(mats.at("red").has_kd);
            REQUIRE(mats.at("red").kd[0] == 1.f);
            REQUIRE(mats.at("red").kd[1] == 0.f);
        }
        THEN("a single Kd value means gray, and CRLF line endings are accepted")
        {
            REQUIRE(mats.count("gray") == 1);
            REQUIRE(mats.at("gray").has_kd);
            REQUIRE(mats.at("gray").kd[0] == 0.5f);
            REQUIRE(mats.at("gray").kd[2] == 0.5f);
        }
        THEN("texture options are skipped and the file name is kept")
        {
            REQUIRE(mats.at("textured").map_kd == "wood.png");
        }
        THEN("a material without Kd has no diffuse color")
        {
            REQUIRE_FALSE(mats.at("no_kd").has_kd);
        }
    }
    GIVEN("a missing file")
    {
        ObjParser::MtlData mats;
        REQUIRE_FALSE(ObjParser::mtlparse("/nonexistent/path/none.mtl", mats));
    }
}

SCENARIO("Parsing OBJ vertex colors", "[obj]")
{
    GIVEN("vertices with a fourth w component")
    {
        std::istringstream in("v 1 2 3 2\nv 4 5 6\n");
        ObjParser::ObjData data;
        REQUIRE(ObjParser::objparse(in, data));
        THEN("w is kept and no colors are recorded")
        {
            REQUIRE(data.coordinates.size() == 8);
            REQUIRE(data.coordinates[3] == 2.f);
            REQUIRE(data.coordinates[7] == 1.f);
            REQUIRE(data.colors.empty());
        }
    }
    GIVEN("vertices with r g b")
    {
        std::istringstream in("v 1 2 3 0.1 0.2 0.3\nv 4 5 6 1 0 0\n");
        ObjParser::ObjData data;
        REQUIRE(ObjParser::objparse(in, data));
        THEN("positions and colors are separated")
        {
            REQUIRE(data.coordinates.size() == 8);
            REQUIRE(data.coordinates[0] == 1.f);
            REQUIRE(data.coordinates[3] == 1.f);
            REQUIRE(data.colors.size() == 6);
            REQUIRE(data.colors[0] == 0.1f);
            REQUIRE(data.colors[3] == 1.f);
        }
    }
    GIVEN("vertices with r g b a")
    {
        std::istringstream in("v 1 2 3 0.1 0.2 0.3 1\n");
        ObjParser::ObjData data;
        REQUIRE(ObjParser::objparse(in, data));
        THEN("alpha is ignored") { REQUIRE(data.colors.size() == 3); }
    }
    GIVEN("only some vertices carry a color")
    {
        std::istringstream in("v 0 0 0\nv 1 0 0 1 0 0\nv 2 0 0\n");
        ObjParser::ObjData data;
        REQUIRE(ObjParser::objparse(in, data));
        THEN("colors stay parallel to the vertices, with -1 for the missing ones")
        {
            REQUIRE(data.colors.size() == 9);
            REQUIRE(data.colors[0] == -1.f);
            REQUIRE(data.colors[3] == 1.f);
            REQUIRE(data.colors[6] == -1.f);
        }
    }
}

SCENARIO("Loading an OBJ with material colors", "[obj]")
{
    TempDir dir;
    GIVEN("a cube whose quads use two materials")
    {
        std::string obj = "mtllib cube.mtl\n";
        obj += CUBE_GEOMETRY;
        obj += "usemtl red\n";
        for (int i = 0; i < 3; ++i) obj += CUBE_FACES_BY_QUAD[i];
        obj += "usemtl blue\n";
        for (int i = 3; i < 6; ++i) obj += CUBE_FACES_BY_QUAD[i];
        const auto path = dir.write("cube.obj", obj);
        dir.write("cube.mtl", "newmtl red\nKd 1 0 0\nnewmtl blue\nKd 0 0 1\n");

        auto result = Biz::load_obj_with_colors(path);
        REQUIRE(result.has_value());

        THEN("each triangle gets the color of its quad's material")
        {
            REQUIRE(result->face_colors.size() == 12);
            for (size_t i = 0; i < 12; ++i) {
                const auto& fc = result->face_colors[i];
                REQUIRE(fc.material.has_value());
                const Biz::ObjRgb8 expected = i < 6 ? Biz::ObjRgb8{255, 0, 0} : Biz::ObjRgb8{0, 0, 255};
                for (int k = 0; k < 3; ++k)
                    REQUIRE(corner(fc, k) == expected);
            }
            REQUIRE(result->warnings.empty());
        }
        THEN("plain load_obj still works")
        {
            auto mesh = Biz::load_obj(path);
            REQUIRE(mesh.has_value());
            REQUIRE(mesh->its.indices.size() == 12);
        }
    }
    GIVEN("a material library that is missing")
    {
        std::string obj = "mtllib missing.mtl\n";
        obj += CUBE_GEOMETRY;
        obj += "usemtl red\n";
        for (int i = 0; i < 6; ++i) obj += CUBE_FACES_BY_QUAD[i];
        auto result = Biz::load_obj_with_colors(dir.write("missing.obj", obj));
        REQUIRE(result.has_value());
        THEN("the model loads uncolored with a warning")
        {
            REQUIRE(result->face_colors.empty());
            REQUIRE(result->warnings.size() == 1);
        }
    }
    GIVEN("a textured material")
    {
        std::string obj = "mtllib t.mtl\n";
        obj += CUBE_GEOMETRY;
        obj += "usemtl wood\n";
        for (int i = 0; i < 6; ++i) obj += CUBE_FACES_BY_QUAD[i];
        dir.write("t.mtl", "newmtl wood\nKd 0.8 0.4 0.2\nmap_Kd wood.png\n");
        auto result = Biz::load_obj_with_colors(dir.write("t.obj", obj));
        REQUIRE(result.has_value());
        THEN("Kd is still used and the texture is flagged in the warnings")
        {
            REQUIRE(result->face_colors.size() == 12);
            REQUIRE(corner(result->face_colors[0], 0) == Biz::ObjRgb8{204, 102, 51});
            REQUIRE(result->warnings.size() == 1);
        }
    }
}

SCENARIO("Loading an OBJ with vertex colors", "[obj]")
{
    TempDir dir;
    GIVEN("a cube with colored corners")
    {
        std::string obj =
            "v 0 0 0 1 0 0\nv 1 0 0 0 1 0\nv 1 1 0 0 0 1\nv 0 1 0 1 1 1\n"
            "v 0 0 1 0 0 0\nv 1 0 1 0 0 0\nv 1 1 1 0 0 0\nv 0 1 1 0 0 0\n";
        for (int i = 0; i < 6; ++i) obj += CUBE_FACES_BY_QUAD[i];
        auto result = Biz::load_obj_with_colors(dir.write("vc.obj", obj));
        REQUIRE(result.has_value());

        THEN("triangles get their corner colors, quads split as (0,1,2) and (0,2,3)")
        {
            REQUIRE(result->face_colors.size() == 12);
            // First quad is "f 1 4 3 2" -> vertices red(1), white(4), blue(3), green(2).
            const auto& t0 = result->face_colors[0];
            const auto& t1 = result->face_colors[1];
            REQUIRE(t0.vertex.has_value());
            REQUIRE(corner(t0, 0) == Biz::ObjRgb8{255, 0, 0});
            REQUIRE(corner(t0, 1) == Biz::ObjRgb8{255, 255, 255});
            REQUIRE(corner(t0, 2) == Biz::ObjRgb8{0, 0, 255});
            REQUIRE(corner(t1, 0) == Biz::ObjRgb8{255, 0, 0});
            REQUIRE(corner(t1, 1) == Biz::ObjRgb8{0, 0, 255});
            REQUIRE(corner(t1, 2) == Biz::ObjRgb8{0, 255, 0});
        }
    }
    GIVEN("an inside-out cube whose vertex colors encode the position")
    {
        // Same cube, each quad listed in the opposite order, so the mesh gets flipped on load.
        std::string obj;
        for (int i = 0; i < 8; ++i) {
            const int x = (i == 1 || i == 2 || i == 5 || i == 6) ? 1 : 0;
            const int y = (i == 2 || i == 3 || i == 6 || i == 7) ? 1 : 0;
            const int z = i >= 4 ? 1 : 0;
            obj += "v " + std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(z) + " " +
                   std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(z) + "\n";
        }
        obj += "f 1 2 3 4\nf 8 7 6 5\nf 5 6 2 1\nf 6 7 3 2\nf 7 8 4 3\nf 8 5 1 4\n";
        auto result = Biz::load_obj_with_colors(dir.write("inside_out.obj", obj));
        REQUIRE(result.has_value());
        THEN("every corner color still belongs to the vertex at that corner")
        {
            REQUIRE(result->face_colors.size() == result->mesh.its.indices.size());
            for (size_t f = 0; f < result->face_colors.size(); ++f) {
                for (int k = 0; k < 3; ++k) {
                    const auto& v = result->mesh.its.vertices[result->mesh.its.indices[f][k]];
                    const auto c = corner(result->face_colors[f], k);
                    REQUIRE(c == Biz::ObjRgb8{std::uint8_t(v.x() * 255), std::uint8_t(v.y() * 255), std::uint8_t(v.z() * 255)});
                }
            }
        }
    }
    GIVEN("colors written as 0..255")
    {
        std::string obj =
            "v 0 0 0 255 0 0\nv 1 0 0 0 255 0\nv 1 1 0 0 0 255\nv 0 1 0 255 255 255\n"
            "v 0 0 1 0 0 0\nv 1 0 1 0 0 0\nv 1 1 1 0 0 0\nv 0 1 1 0 0 0\n";
        for (int i = 0; i < 6; ++i) obj += CUBE_FACES_BY_QUAD[i];
        auto result = Biz::load_obj_with_colors(dir.write("vc255.obj", obj));
        REQUIRE(result.has_value());
        THEN("they are normalized")
        {
            REQUIRE(corner(result->face_colors[0], 0) == Biz::ObjRgb8{255, 0, 0});
            REQUIRE(corner(result->face_colors[0], 1) == Biz::ObjRgb8{255, 255, 255});
        }
    }
    GIVEN("a face that has a material and vertex colors")
    {
        std::string obj = "mtllib m.mtl\n";
        obj += "v 0 0 0 1 0 0\nv 1 0 0 1 0 0\nv 1 1 0 1 0 0\nv 0 1 0 1 0 0\n"
               "v 0 0 1 1 0 0\nv 1 0 1 1 0 0\nv 1 1 1 1 0 0\nv 0 1 1 1 0 0\n";
        obj += "usemtl green\n";
        obj += CUBE_FACES_BY_QUAD[0];
        obj += "usemtl unknown\n";
        for (int i = 1; i < 6; ++i) obj += CUBE_FACES_BY_QUAD[i];
        dir.write("m.mtl", "newmtl green\nKd 0 1 0\n");
        auto result = Biz::load_obj_with_colors(dir.write("both.obj", obj));
        REQUIRE(result.has_value());
        THEN("the material wins, and faces with an unknown material fall back to vertex colors")
        {
            REQUIRE(result->face_colors[0].material.has_value());
            REQUIRE(corner(result->face_colors[0], 0) == Biz::ObjRgb8{0, 255, 0});
            // The vertex colors are kept as well, for when they are asked for explicitly.
            REQUIRE(corner(result->face_colors[0], 0, Biz::ObjColorSource::Vertex) == Biz::ObjRgb8{255, 0, 0});
            REQUIRE_FALSE(result->face_colors[2].material.has_value());
            REQUIRE(corner(result->face_colors[2], 0) == Biz::ObjRgb8{255, 0, 0});
            REQUIRE_FALSE(result->face_colors[2].corners(Biz::ObjColorSource::Material).has_value());
        }
    }
    GIVEN("a model without any color")
    {
        std::string obj = CUBE_GEOMETRY;
        for (int i = 0; i < 6; ++i) obj += CUBE_FACES_BY_QUAD[i];
        auto result = Biz::load_obj_with_colors(dir.write("plain.obj", obj));
        REQUIRE(result.has_value());
        THEN("no face colors are produced") { REQUIRE(result->face_colors.empty()); }
    }
}
