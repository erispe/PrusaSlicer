#include "Slic3r/Biz/Algorithms/FacetsAnnotation.hpp"

#include "Slic3r/Biz/Algorithms/ModelVolume.hpp"
#include "Slic3r/Biz/Algorithms/TriangleSelector.hpp"

#include <algorithm>
#include <cassert>

namespace Slic3r::Biz::Algorithms::FacetsAnnotation {

bool has_facets(const Domain::FacetsAnnotation& facets_annotation, TriangleStateType type)
{
    return TriangleSelector::has_facets(facets_annotation.triangle_splitting_data, type);
}

indexed_triangle_set get_facets(const Domain::FacetsAnnotation& facets_annotation, const Domain::ModelVolume& model_volume, TriangleStateType type)
{
    TriangleSelector selector(model_volume.mesh());
    // Reset of TriangleSelector is done inside TriangleSelector's constructor, so we don't need it
    // to perform it again in deserialize().
    selector.deserialize(facets_annotation.triangle_splitting_data, false);
    return selector.get_facets(type);
}

indexed_triangle_set get_facets_strict(const Domain::FacetsAnnotation& facets_annotation, const Domain::ModelVolume& model_volume, TriangleStateType type)
{
    TriangleSelector selector(model_volume.mesh());
    // Reset of TriangleSelector is done inside TriangleSelector's constructor, so we don't need it
    // to perform it again in deserialize().
    selector.deserialize(facets_annotation.triangle_splitting_data, false);
    return selector.get_facets_strict(type);
}

Domain::indexed_triangle_set_with_color get_all_facets_with_colors(const Domain::FacetsAnnotation& facets_annotation, const Domain::ModelVolume& model_volume)
{
    TriangleSelector selector(model_volume.mesh());
    // Reset of TriangleSelector is done inside TriangleSelector's constructor, so we don't need it
    // to perform it again in deserialize().
    selector.deserialize(facets_annotation.triangle_splitting_data, false);
    return selector.get_all_facets_with_colors();
}

Domain::indexed_triangle_set_with_color get_all_facets_strict_with_colors(const Domain::FacetsAnnotation& facets_annotation, const Domain::ModelVolume& model_volume)
{
    TriangleSelector selector(model_volume.mesh());
    // Reset of TriangleSelector is done inside TriangleSelector's constructor, so we don't need it
    // to perform it again in deserialize().
    selector.deserialize(facets_annotation.triangle_splitting_data, false);
    return selector.get_all_facets_strict_with_colors();
}

Domain::TriangleSelector::TriangleSplittingData paint_facets(const Domain::TriangleMesh& mesh, const std::vector<TriangleStateType>& states)
{
    assert(states.size() == mesh.its.indices.size());
    TriangleSelector selector(mesh);
    const size_t count = std::min(states.size(), mesh.its.indices.size());
    for (size_t i = 0; i < count; ++i) {
        if (states[i] != TriangleStateType::NONE)
            selector.set_facet(int(i), states[i]);
    }
    return selector.serialize();
}

ColorPaintingResult paint_facets_by_colors(
    const Domain::TriangleMesh& mesh,
    const std::vector<FacetCornerColors>& corner_colors,
    const ColorMatch::ColorMapper& mapper,
    float max_edge_length
)
{
    assert(corner_colors.size() == mesh.its.indices.size());
    TriangleSelector selector(mesh);
    const size_t count = std::min(corner_colors.size(), mesh.its.indices.size());

    for (size_t facet = 0; facet < count; ++facet) {
        if (! corner_colors[facet])
            continue;
        const std::array<Domain::ColorRGB, 3>& corners = *corner_colors[facet];

        if (corners[0] == corners[1] && corners[1] == corners[2]) {
            selector.set_facet(int(facet), static_cast<TriangleStateType>(mapper.nearest(corners[0])));
            continue;
        }

        const std::array<ColorMatch::Lab, 3> corner_labs = {
            ColorMatch::srgb_to_lab(corners[0]), ColorMatch::srgb_to_lab(corners[1]), ColorMatch::srgb_to_lab(corners[2]),
        };
        const auto& indices = mesh.its.indices[facet];
        const Vec3f& a = mesh.its.vertices[indices[0]];
        const Vec3f& b = mesh.its.vertices[indices[1]];
        const Vec3f& c = mesh.its.vertices[indices[2]];
        const Vec3f v0 = b - a, v1 = c - a;
        const float d00 = v0.dot(v0), d01 = v0.dot(v1), d11 = v1.dot(v1);
        const float denominator = d00 * d11 - d01 * d01;

        auto state_at = [&](const Vec3f& point) {
            // Barycentric weights of the point on the facet.
            float wb = 1.f / 3.f, wc = 1.f / 3.f;
            if (std::abs(denominator) > 1e-20f) {
                const Vec3f v2 = point - a;
                const float d20 = v2.dot(v0), d21 = v2.dot(v1);
                wb = (d11 * d20 - d01 * d21) / denominator;
                wc = (d00 * d21 - d01 * d20) / denominator;
            }
            // Keep the weights inside the facet, as the point may be off it by rounding.
            wb = std::clamp(wb, 0.f, 1.f);
            wc = std::clamp(wc, 0.f, 1.f - wb);
            const float wa = 1.f - wb - wc;
            const ColorMatch::Lab lab{
                wa * corner_labs[0].L + wb * corner_labs[1].L + wc * corner_labs[2].L,
                wa * corner_labs[0].a + wb * corner_labs[1].a + wc * corner_labs[2].a,
                wa * corner_labs[0].b + wb * corner_labs[1].b + wc * corner_labs[2].b,
            };
            return static_cast<TriangleStateType>(mapper.nearest_for_lab(lab));
        };
        selector.paint_facet_by_function(int(facet), state_at, max_edge_length);
    }

    ColorPaintingResult result;
    for (const ColorMatch::PaletteEntry& entry : mapper.palette()) {
        if (const int leaves = selector.num_facets(static_cast<TriangleStateType>(entry.extruder_id)); leaves > 0)
            result.leaves_per_extruder[entry.extruder_id] = size_t(leaves);
    }
    result.data = selector.serialize();
    return result;
}

} // namespace Slic3r::Biz::Algorithms::FacetsAnnotation
