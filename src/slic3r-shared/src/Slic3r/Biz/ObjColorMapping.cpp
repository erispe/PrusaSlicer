#include "Slic3r/Biz/ObjColorMapping.hpp"

namespace Slic3r::Biz {

using Domain::ColorRGB;

Algorithms::FacetsAnnotation::ColorPaintingResult paint_obj_colors(
    const Domain::TriangleMesh& mesh,
    const std::vector<ObjFaceColor>& face_colors,
    const Algorithms::ColorMatch::ColorMapper& mapper,
    float max_edge_length
)
{
    auto to_color = [](const ObjRgb8& c) { return ColorRGB(c.r, c.g, c.b); };

    std::vector<Algorithms::FacetsAnnotation::FacetCornerColors> corner_colors;
    corner_colors.reserve(face_colors.size());
    for (const ObjFaceColor& face : face_colors) {
        if (face.source == ObjFaceColor::Source::None) {
            corner_colors.emplace_back(std::nullopt);
        } else {
            corner_colors.push_back(std::array<ColorRGB, 3>{
                to_color(face.corners[0]), to_color(face.corners[1]), to_color(face.corners[2])});
        }
    }
    return Algorithms::FacetsAnnotation::paint_facets_by_colors(mesh, corner_colors, mapper, max_edge_length);
}

} // namespace Slic3r::Biz
