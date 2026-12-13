#pragma once

#include <map>
#include <vector>

#include "Slic3r/Biz/Algorithms/ColorMatch.hpp"
#include "Slic3r/Biz/Algorithms/FacetsAnnotation.hpp"
#include "Slic3r/Biz/Format/OBJ.hpp"
#include "Slic3r/Domain/TriangleMesh.hpp"

namespace Slic3r::Biz {

/// Finest triangle edge (mm) that painting from model colors splits down to; about the width of an extrusion.
inline constexpr float DEFAULT_COLOR_PAINTING_MAX_EDGE_MM = 0.5f;

/**
 * @brief Paints an OBJ model with the extruders closest to its material or vertex colors.
 *
 * A material color paints its whole triangle. Vertex colors are interpolated across each triangle,
 * which is split where the closest extruder changes, see Algorithms::FacetsAnnotation::paint_facets_by_colors().
 * The returned data is suitable for FacetsAnnotation::set_data().
 *
 * @param mesh        The mesh the colors were loaded with.
 * @param face_colors One entry per triangle of the mesh, as returned by load_obj_with_colors().
 */
Algorithms::FacetsAnnotation::ColorPaintingResult paint_obj_colors(
    const Domain::TriangleMesh& mesh,
    const std::vector<ObjFaceColor>& face_colors,
    const Algorithms::ColorMatch::ColorMapper& mapper,
    float max_edge_length = DEFAULT_COLOR_PAINTING_MAX_EDGE_MM
);

} // namespace Slic3r::Biz
