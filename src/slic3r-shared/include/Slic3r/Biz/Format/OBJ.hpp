#pragma once

#include "Slic3r/Domain/TriangleMesh.hpp"
#include "tl/expected.hpp"

#include <array>
#include <cstdint>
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

/// Color information of one triangle of a loaded OBJ file.
struct ObjFaceColor
{
    enum class Source : std::uint8_t
    {
        None,     ///< The triangle has no color information.
        Material, ///< Diffuse color (Kd) of the face's .mtl material. All three corners are equal.
        Vertex,   ///< Per-vertex colors ("v x y z r g b"). The corners are in triangle index order.
    };

    Source                    source = Source::None;
    std::array<ObjRgb8, 3>    corners{};
};

struct ObjLoadResult
{
    Domain::TriangleMesh mesh;
    /// One entry per triangle of `mesh`, in the same order. Empty if the file carries no usable color.
    /// A face with a material color uses it, otherwise it falls back to vertex colors.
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
