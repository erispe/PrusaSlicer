#pragma once

#include "Slic3r/Biz/Algorithms/TriangleMesh.hpp"
#include "Slic3r/Domain/FacetsAnnotation.hpp"
#include "Slic3r/Domain/TriangleSelector.hpp"

#include <array>
#include <map>
#include <optional>
#include <vector>

#include "Slic3r/Biz/Algorithms/ColorMatch.hpp"

namespace Slic3r::Biz::Algorithms::FacetsAnnotation {

bool has_facets(const Domain::FacetsAnnotation &facets_annotation, Domain::TriangleSelector::TriangleStateType type);

indexed_triangle_set get_facets(const Domain::FacetsAnnotation &facets_annotation, const Domain::ModelVolume &model_volume, Domain::TriangleSelector::TriangleStateType type);
indexed_triangle_set get_facets_strict(const Domain::FacetsAnnotation &facets_annotation, const Domain::ModelVolume &model_volume, Domain::TriangleSelector::TriangleStateType type);

Domain::indexed_triangle_set_with_color get_all_facets_with_colors(const Domain::FacetsAnnotation &facets_annotation, const Domain::ModelVolume &model_volume);
Domain::indexed_triangle_set_with_color get_all_facets_strict_with_colors(const Domain::FacetsAnnotation &facets_annotation, const Domain::ModelVolume &model_volume);

/**
 * @brief Builds painting data that paints each facet of the mesh with one state.
 *
 * @param mesh   The mesh the painting is for.
 * @param states One state per facet of the mesh, in facet order. For multi-material painting the state of
 *               extruder N (1-based) is TriangleStateType(N). Facets with TriangleStateType::NONE stay unpainted.
 * @return Serialized painting, suitable for FacetsAnnotation::set_data().
 */
Domain::TriangleSelector::TriangleSplittingData paint_facets(
    const Domain::TriangleMesh& mesh,
    const std::vector<Domain::TriangleSelector::TriangleStateType>& states
);

/// Colors at the three corners of a facet, in the order of the facet's vertex indices. Not set if the facet has no color.
using FacetCornerColors = std::optional<std::array<Domain::ColorRGB, 3>>;

struct ColorPaintingResult
{
    Domain::TriangleSelector::TriangleSplittingData data;
    /// Painted leaf triangles per extruder id, after splitting.
    std::map<unsigned int, size_t> leaves_per_extruder;
};

/**
 * @brief Paints the mesh with the palette extruders closest to a color that varies across each facet.
 *
 * The color of a point of a facet is interpolated (in L*a*b*) from the colors of its corners. A facet whose
 * corners agree becomes one painted triangle. Otherwise it is split where the closest extruder changes,
 * down to triangles with edges up to max_edge_length, so that borders between colors are smooth
 * even on a coarse mesh.
 *
 * @param corner_colors   One entry per facet of the mesh. Facets without a color stay unpainted.
 * @param max_edge_length Finest split, in the unit of the mesh (mm). Larger values paint faster and give coarser borders.
 */
ColorPaintingResult paint_facets_by_colors(
    const Domain::TriangleMesh& mesh,
    const std::vector<FacetCornerColors>& corner_colors,
    const ColorMatch::ColorMapper& mapper,
    float max_edge_length
);

} // namespace Slic3r::Biz::Algorithms::FacetsAnnotation
