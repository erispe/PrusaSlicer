#pragma once

#include "Slic3r/App/ColorMix/BlendRecipeTile.hpp"
#include "Slic3r/Biz/ObservableListSortFilter.hpp"

#include <functional>

namespace Slic3r::App::ColorMix {

/**
 * @brief Palette order of blend tiles: fewer extruders first, then by hue bucket and lightness,
 * grays last. Shared by the Color Mix and the Color Mapping panels.
 */
bool blend_tile_palette_less(const BlendTileData& lhs, const BlendTileData& rhs);

class BlendPresetSortFilter : public Biz::ObservableListSortFilter<BlendTileData, size_t>
{
public:
    using FnExtruderEnabled = std::function<bool(unsigned int extruder_id_1based)>;

    explicit BlendPresetSortFilter(FnExtruderEnabled is_extruder_enabled);

private:
    FnExtruderEnabled m_is_extruder_enabled;
};

} // namespace Slic3r::App::ColorMix
