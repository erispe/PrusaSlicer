#pragma once

#include "Slic3r/Domain/TriangleMesh.hpp"
#include "tl/expected.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Slic3r::Domain {
    class Model;
}

namespace Slic3r::Biz {

struct ObjRgb8
{
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;

    bool operator==(const ObjRgb8& other) const { return r == other.r && g == other.g && b == other.b; }
};

/// Which color information of an OBJ file to use.
enum class ObjColorSource : std::uint8_t
{
    Material, ///< Diffuse color (Kd) of the face's .mtl material.
    Vertex,   ///< Per-vertex colors ("v x y z r g b").
};

/// Color information of one triangle of a loaded OBJ file.
struct ObjFaceColor
{
    /// Diffuse color (Kd) of the face's material, if it has one.
    std::optional<ObjRgb8> material;
    /// Vertex colors of the triangle's corners, in triangle index order. Set if all three corners have one.
    std::optional<std::array<ObjRgb8, 3>> vertex;

    bool has_color() const { return material.has_value() || vertex.has_value(); }

    /**
     * @brief Colors of the three corners to paint with.
     *
     * @param source Which color information to use. By default the material color if the face has one,
     *               otherwise the vertex colors.
     * @return Nothing if the face has no color of the requested kind.
     */
    std::optional<std::array<ObjRgb8, 3>> corners(std::optional<ObjColorSource> source = std::nullopt) const
    {
        if (source == ObjColorSource::Vertex)
            return vertex;
        if (material)
            return std::array<ObjRgb8, 3>{*material, *material, *material};
        if (source == ObjColorSource::Material)
            return std::nullopt;
        return vertex;
    }
};

/// Whether any face has the given kind of color.
inline bool has_color_source(const std::vector<ObjFaceColor>& face_colors, ObjColorSource source)
{
    for (const ObjFaceColor& face : face_colors) {
        if (source == ObjColorSource::Material ? face.material.has_value() : face.vertex.has_value())
            return true;
    }
    return false;
}

struct ObjLoadResult
{
    Domain::TriangleMesh mesh;
    /// One entry per triangle of `mesh`, in the same order. Empty if the file carries no usable color.
    /// Material and vertex colors are kept apart, see ObjFaceColor::corners() for choosing between them.
    std::vector<ObjFaceColor> face_colors;
    /// Problems that did not prevent loading (missing .mtl, textured materials, ...), for display to the user.
    std::vector<std::string> warnings;
};

tl::expected<Domain::TriangleMesh, std::string> load_obj(const std::string& path);

/// Like load_obj(), but also extracts per-face colors from .mtl materials and vertex colors.
tl::expected<ObjLoadResult, std::string> load_obj_with_colors(const std::string& path);
bool store_obj(const std::string& path, const Domain::TriangleMesh& mesh);
bool store_obj(const std::string& path, Domain::Model* model);

}; // namespace Slic3r::Biz
