#pragma once

#include <map>
#include <string>
#include <optional>
#include <vector>

#include "Slic3r/Biz/Algorithms/ColorMatch.hpp"
#include "Slic3r/Biz/Algorithms/FacetsAnnotation.hpp"
#include "Slic3r/Biz/Format/OBJ.hpp"
#include "Slic3r/Domain/ElementRef.hpp"
#include "Slic3r/Domain/TriangleMesh.hpp"

namespace Slic3r::Biz {

/// Finest triangle edge (mm) that painting from model colors splits down to; about the width of an extrusion.
inline constexpr float DEFAULT_COLOR_PAINTING_MAX_EDGE_MM = 0.5f;

/// Colors read from the source file of a volume, waiting to be assigned to extruders.
struct VolumeColors
{
    /// The volume to paint. A volume_id of 0 means the first volume of the object.
    Domain::ElementRef volume;
    std::string file_name;
    std::vector<ObjFaceColor> face_colors;
    /// Problems found while reading the colors that the user should hear about.
    std::vector<std::string> warnings;
};

/**
 * @brief Paints an OBJ model with the extruders closest to its material or vertex colors.
 *
 * A material color paints its whole triangle. Vertex colors are interpolated across each triangle,
 * which is split where the closest extruder changes, see Algorithms::FacetsAnnotation::paint_facets_by_colors().
 * The returned data is suitable for FacetsAnnotation::set_data().
 *
 * @param mesh        The mesh the colors were loaded with.
 * @param face_colors One entry per triangle of the mesh, as returned by load_obj_with_colors().
 * @param source      Which color information to use, by default the material color of a face if it has one,
 *                    otherwise its vertex colors. Faces without a color of that kind stay unpainted.
 */
Algorithms::FacetsAnnotation::ColorPaintingResult paint_obj_colors(
    const Domain::TriangleMesh& mesh,
    const std::vector<ObjFaceColor>& face_colors,
    const Algorithms::ColorMatch::ColorMapper& mapper,
    std::optional<ObjColorSource> source = std::nullopt,
    float max_edge_length = DEFAULT_COLOR_PAINTING_MAX_EDGE_MM
);

} // namespace Slic3r::Biz
