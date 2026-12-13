#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <tl/expected.hpp>

#include "Slic3r/Biz/Algorithms/VirtualExtruderPresets.hpp"
#include "Slic3r/Domain/Color.hpp"
#include "Slic3r/Domain/VirtualExtruder.hpp"

namespace Slic3r::Biz::Algorithms::ColorMatch {

/// CIE L*a*b* color (D65 white point).
struct Lab
{
    float L = 0.f;
    float a = 0.f;
    float b = 0.f;
};

/// Converts an sRGB color (components in 0..1) to CIE L*a*b*.
Lab srgb_to_lab(const Domain::ColorRGB& color);

/// Color difference by CIEDE2000. 0 means identical; ~1 is barely noticeable, ~100 is black vs. white.
float delta_e_2000(const Lab& first, const Lab& second);

/// One color that source colors can be matched to.
struct PaletteEntry
{
    /// 1-based extruder number (physical or virtual).
    unsigned int extruder_id = 0;
    /// Color the extruder produces, in sRGB.
    Domain::ColorRGB color;
};

/**
 * @brief Builds the palette of colors that source colors can be matched to.
 *
 * Contains the physical extruders (ids 1..N) followed by the virtual extruders, whose colors are
 * their effective colors (user-assigned, or blended from their components). Virtual extruders
 * whose color cannot be determined are left out.
 *
 * @param physical_colors_0based Color of each physical extruder, index 0 being extruder 1.
 * @param virtual_extruders      All virtual extruders defined for the project.
 * @param selected_ids           If set, only extruders with these 1-based ids are included. Use it to limit
 *                               the palette to what the user picked. If empty, all extruders are included.
 */
std::vector<PaletteEntry> build_palette(
    const std::vector<Domain::ColorRGB>& physical_colors_0based,
    const Domain::VirtualExtruders& virtual_extruders,
    const std::optional<std::vector<unsigned int>>& selected_ids = std::nullopt
);

/// Highest extruder id that painting can store (TriangleStateType holds 0..254).
inline constexpr unsigned int MAX_PAINTABLE_EXTRUDER_ID = 254;

/**
 * @brief The palette for matching colors, with blends that do not exist in the project yet.
 */
struct PalettePlan
{
    std::vector<PaletteEntry> palette;
    /// Virtual extruders for the new blends that were added to the palette, with their ids already assigned.
    /// They are only worth creating in the project if something gets painted with them.
    Domain::VirtualExtruders new_virtual_extruders;
};

/**
 * @brief Builds a palette from chosen physical and virtual extruders plus blends not in the project yet.
 *
 * Each new blend gets a free virtual extruder id, and its color is the predicted mix of its components.
 * A blend that equals an existing virtual extruder is not added again, the existing one is used instead.
 *
 * @param selected_ids  1-based ids of the physical and existing virtual extruders to use, all if not set.
 * @param new_blends    Blends to add to the palette, e.g. the tiles chosen in the blend grid.
 * @param first_free_id Lowest id to give to a new blend.
 * @param reserved_ids  Ids that must not be given out, e.g. the virtual extruders of other printers.
 * @return The plan, or an error if the blends need more ids than painting can store.
 */
tl::expected<PalettePlan, std::string> plan_palette(
    const std::vector<Domain::ColorRGB>& physical_colors_0based,
    const Domain::VirtualExtruders& existing_virtual_extruders,
    const std::optional<std::vector<unsigned int>>& selected_ids,
    const std::vector<VirtualExtruderPresets::BlendPreset>& new_blends,
    unsigned int first_free_id,
    const std::set<unsigned int>& reserved_ids
);

/**
 * @brief Palette ids for a choice of physical extruders: the chosen ones plus every virtual extruder
 *        that only needs chosen physical extruders.
 *
 * Excluding a physical extruder therefore also excludes the blends and gradients that use it.
 *
 * @param chosen_physical_ids_1based The physical extruders to keep.
 */
std::vector<unsigned int> palette_ids_for_physical_choice(
    const std::vector<unsigned int>& chosen_physical_ids_1based,
    const Domain::VirtualExtruders& virtual_extruders
);

/**
 * @brief The new virtual extruders of the plan that something was painted with.
 *
 * @param leaves_per_extruder Painted triangles per extruder id, as returned by painting.
 */
Domain::VirtualExtruders used_new_virtual_extruders(
    const PalettePlan& plan,
    const std::map<unsigned int, size_t>& leaves_per_extruder
);

/**
 * @brief Finds the palette entry perceptually closest to a given color.
 *
 * Results are cached per 8-bit RGB value, so models with many faces of a few distinct colors
 * cost one palette scan per distinct color. Not thread-safe (the cache is mutated by lookups).
 */
class ColorMapper
{
public:
    /// The palette must not be empty.
    explicit ColorMapper(std::vector<PaletteEntry> palette);

    /// Extruder id of the palette entry closest to the color. Ties go to the entry listed first.
    unsigned int nearest(const Domain::ColorRGB& color) const;

    /**
     * @brief Extruder id for a triangle with three corner colors.
     *
     * The corner colors are averaged in L*a*b* space, so the result is the extruder closest to the
     * triangle's overall appearance.
     */
    unsigned int nearest_for_triangle(const std::array<Domain::ColorRGB, 3>& corners) const;

    /// Extruder id of the palette entry closest to a Lab color. Cached like nearest(), by the 8-bit sRGB of the color.
    unsigned int nearest_for_lab(const Lab& lab) const;

    const std::vector<PaletteEntry>& palette() const { return m_palette; }

private:
    unsigned int nearest_lab(const Lab& lab) const;

    std::vector<PaletteEntry> m_palette;
    std::vector<Lab>          m_palette_lab;
    mutable std::unordered_map<std::uint32_t, unsigned int> m_cache;
};

} // namespace Slic3r::Biz::Algorithms::ColorMatch
