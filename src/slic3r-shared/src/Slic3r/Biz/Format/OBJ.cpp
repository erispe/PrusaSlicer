#include "Slic3r/Biz/Format/OBJ.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <cassert>
#include <cstring>

#include "fmt/format.h"

#include "Slic3r/Biz/Algorithms/Model.hpp"
#include "Slic3r/Biz/Algorithms/TriangleMesh.hpp"
#include "objparser.hpp"

namespace Slic3r::Biz {

namespace {

ObjRgb8 to_rgb8(const float rgb[3], float scale)
{
    auto conv = [scale](float v) {
        return std::uint8_t(std::clamp(std::lround(v * scale * 255.f), 0l, 255l));
    };
    return {conv(rgb[0]), conv(rgb[1]), conv(rgb[2])};
}

std::string trim(const std::string& s)
{
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

std::string directory_of(const std::string& path)
{
    const auto pos = path.find_last_of("/\\");
    return pos == std::string::npos ? std::string() : path.substr(0, pos + 1);
}

// Loads all .mtl files referenced by the OBJ. A mtllib line may list several files, or name one file containing spaces.
void load_materials(const std::string& obj_path, const ObjParser::ObjData& data, ObjParser::MtlData& materials, std::vector<std::string>& warnings)
{
    const std::string dir = directory_of(obj_path);
    for (const std::string& line : data.mtllibs) {
        const std::string whole = trim(line);
        if (whole.empty())
            continue;
        if (ObjParser::mtlparse((dir + whole).c_str(), materials))
            continue;
        // Try to treat the line as a list of file names.
        bool any = false;
        size_t pos = 0;
        while (pos < whole.size()) {
            size_t end = whole.find_first_of(" \t", pos);
            if (end == std::string::npos)
                end = whole.size();
            if (end > pos)
                any |= ObjParser::mtlparse((dir + whole.substr(pos, end - pos)).c_str(), materials);
            pos = end + 1;
        }
        if (! any)
            warnings.push_back(fmt::format("Material library '{}' could not be read.", whole));
    }
}

tl::expected<ObjLoadResult, std::string> load_obj_impl(const std::string& path, bool with_colors)
{
    // Parse the OBJ file.
    ObjParser::ObjData data;
    if (! ObjParser::objparse(path.c_str(), data)) {
        return tl::make_unexpected(fmt::format("load_obj: failed to parse {}.", path));
    }
    
    // Count the faces and verify, that all faces are triangular.
    size_t num_faces = 0;
    size_t num_quads = 0;
    for (size_t i = 0; i < data.vertices.size(); ++ i) {
        // Find the end of face.
        size_t j = i;
        for (; j < data.vertices.size() && data.vertices[j].coordIdx != -1; ++ j) ;
        if (size_t num_face_vertices = j - i; num_face_vertices > 0) {
            if (num_face_vertices > 4) {
                // Non-triangular and non-quad faces are not supported as of now.
                return tl::make_unexpected(fmt::format("load_obj: failed to parse {}. The file contains polygons with more than 4 vertices.", path));
            } else if (num_face_vertices < 3) {
                // Non-triangular and non-quad faces are not supported as of now.
                return tl::make_unexpected(fmt::format("load_obj: failed to parse {}. The file contains polygons with less than 2 vertices.", path));
            }
            if (num_face_vertices == 4)
                ++ num_quads;
            ++ num_faces;
            i = j;
        }
    }
    
    // Material and vertex color sources (only when asked for).
    std::vector<ObjFaceColor> face_colors;
    std::vector<std::string>  warnings;
    ObjParser::MtlData        materials;
    float                     vertex_color_scale = 1.f;
    bool                      has_vertex_colors  = false;
    if (with_colors) {
        load_materials(path, data, materials, warnings);
        has_vertex_colors = ! data.colors.empty();
        // Some exporters write 0..255 instead of 0..1.
        if (has_vertex_colors && *std::max_element(data.colors.begin(), data.colors.end()) > 1.f)
            vertex_color_scale = 1.f / 255.f;
        bool any_textured = false;
        for (const auto& [name, mat] : materials)
            any_textured |= ! mat.map_kd.empty();
        if (any_textured)
            warnings.push_back("The model uses textured materials. Textures are not supported, only diffuse material colors (Kd) and vertex colors are used.");
        face_colors.reserve(num_faces + num_quads);
    }
    // Face-start index into data.vertices -> the active "usemtl" for it.
    size_t next_usemtl = 0;
    const ObjParser::MtlMaterial* current_material = nullptr;
    auto vertex_color = [&](int coord_idx) -> std::optional<ObjRgb8> {
        if (! has_vertex_colors || size_t(coord_idx) * 3 + 2 >= data.colors.size())
            return std::nullopt;
        const float* c = &data.colors[size_t(coord_idx) * 3];
        if (c[0] < 0.f || c[1] < 0.f || c[2] < 0.f)
            return std::nullopt;
        return to_rgb8(c, vertex_color_scale);
    };

    // Convert ObjData into indexed triangle set.
    indexed_triangle_set its;
    size_t num_vertices = data.coordinates.size() / 4;
    its.vertices.reserve(num_vertices);
    its.indices.reserve(num_faces + num_quads);
    for (size_t i = 0; i < num_vertices; ++ i) {
        size_t j = i << 2;
        its.vertices.emplace_back(data.coordinates[j], data.coordinates[j + 1], data.coordinates[j + 2]);
    }
    int indices[4];
    for (size_t i = 0; i < data.vertices.size();)
        if (data.vertices[i].coordIdx == -1)
            ++ i;
        else {
            // Apply all "usemtl" statements that precede this face.
            while (next_usemtl < data.usemtls.size() && size_t(data.usemtls[next_usemtl].vertexIdxFirst) <= i) {
                auto it = materials.find(trim(data.usemtls[next_usemtl].name));
                current_material = it == materials.end() ? nullptr : &it->second;
                ++ next_usemtl;
            }
            int cnt = 0;
            while (i < data.vertices.size())
                if (const ObjParser::ObjVertex &vertex = data.vertices[i ++]; vertex.coordIdx == -1) {
                    break;
                } else {
                    assert(cnt < 4);
                    if (vertex.coordIdx < 0 || vertex.coordIdx >= int(its.vertices.size())) {
                        return tl::make_unexpected(fmt::format("load_obj: failed to parse {}. The file contains invalid vertex index.", path));
                    }
                    indices[cnt ++] = vertex.coordIdx;
                }
            if (cnt) {
                assert(cnt == 3 || cnt == 4);
                // Insert one or two faces (triangulate a quad).
                its.indices.push_back(Domain::Index3{indices[0], indices[1], indices[2]});
                if (cnt == 4)
                    its.indices.push_back(Domain::Index3{indices[0], indices[2], indices[3]});

                if (with_colors) {
                    ObjFaceColor fc;
                    if (current_material != nullptr && current_material->has_kd) {
                        // A material color wins over vertex colors.
                        fc.source = ObjFaceColor::Source::Material;
                        fc.corners.fill(to_rgb8(current_material->kd, 1.f));
                    } else if (has_vertex_colors) {
                        std::array<std::optional<ObjRgb8>, 4> c;
                        bool all = true;
                        for (int k = 0; k < cnt; ++ k) {
                            c[k] = vertex_color(indices[k]);
                            all &= c[k].has_value();
                        }
                        if (all) {
                            fc.source = ObjFaceColor::Source::Vertex;
                            fc.corners = {*c[0], *c[1], *c[2]};
                            face_colors.push_back(fc);
                            if (cnt == 4) {
                                // The second triangle of a quad is (0, 2, 3).
                                fc.corners = {*c[0], *c[2], *c[3]};
                                face_colors.push_back(fc);
                            }
                            continue;
                        }
                    }
                    face_colors.push_back(fc);
                    if (cnt == 4)
                        face_colors.push_back(fc);
                }
            }
        }

    if (with_colors) {
        const auto num_uncolored = std::count_if(face_colors.begin(), face_colors.end(),
            [](const ObjFaceColor& fc) { return fc.source == ObjFaceColor::Source::None; });
        if (size_t(num_uncolored) == face_colors.size())
            face_colors.clear();
        else if (num_uncolored > 0)
            warnings.push_back(fmt::format("{} of {} faces have no color information.", num_uncolored, face_colors.size()));
        assert(face_colors.empty() || face_colors.size() == its.indices.size());
    }

    using Biz::Algorithms::TriangleMesh::construct;
    ObjLoadResult result;
    result.mesh = Domain::TriangleMesh(construct(std::move(its)));
    if (result.mesh.empty()) {
        return tl::make_unexpected(fmt::format("load_obj: This OBJ file couldn't be read because it's empty. {}", path));
    }
    if (result.mesh.volume() < 0) {
        result.mesh.flip_triangles();
        // Flipping swaps the second and third vertex of every triangle, the corner colors follow.
        for (ObjFaceColor& face_color : face_colors)
            std::swap(face_color.corners[1], face_color.corners[2]);
    }
    result.face_colors = std::move(face_colors);
    result.warnings    = std::move(warnings);
    return result;
}

} // namespace

tl::expected<Domain::TriangleMesh, std::string> load_obj(const std::string& path)
{
    auto result = load_obj_impl(path, false);
    if (! result)
        return tl::make_unexpected(std::move(result.error()));
    return std::move(result->mesh);
}

tl::expected<ObjLoadResult, std::string> load_obj_with_colors(const std::string& path)
{
    return load_obj_impl(path, true);
}

bool store_obj(const std::string& path, const Domain::TriangleMesh& mesh)
{
    return Algorithms::TriangleMesh::write_obj_file(mesh, path.c_str());
}

bool store_obj(const std::string& path, Domain::Model* model)
{
    Domain::TriangleMesh mesh = Algorithms::Model::flatten_to_mesh(*model);
    return store_obj(path, mesh);
}

}; // namespace Slic3r::Biz
