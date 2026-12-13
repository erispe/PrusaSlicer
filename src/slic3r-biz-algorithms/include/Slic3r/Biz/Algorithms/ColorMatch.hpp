#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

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
