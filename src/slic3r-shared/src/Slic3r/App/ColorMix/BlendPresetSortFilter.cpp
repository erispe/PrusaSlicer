#include "Slic3r/App/ColorMix/BlendPresetSortFilter.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>
#include <utility>

using Slic3r::Biz::Algorithms::VirtualExtruderPresets::PerceptualColor;

namespace Slic3r::App::ColorMix {

const constexpr double MIN_DISTINCT_DELTA_E = 5.0;
const constexpr double ACHROMATIC_CHROMA    = 5.0;
const constexpr double HUE_BUCKET_DEGREES   = 20.0;

namespace {

/**
 * @brief Sort key that lays the presets out as a palette.
 *
 * Chromatic colors come first, grouped into hue buckets and sorted by lightness inside
 * each bucket. The achromatic ones follow, sorted by lightness alone.
 */
std::tuple<int, int, double> palette_sort_key(const PerceptualColor& color)
{
    const double chroma = std::sqrt(color.a * color.a + color.b * color.b);
    if (chroma < ACHROMATIC_CHROMA) {
        return {1, 0, color.lightness};
    }

    double hue_degrees = std::atan2(color.b, color.a) * 180.0 / std::numbers::pi;
    if (hue_degrees < 0.0) {
        hue_degrees += 360.0;
    }

    return {0, static_cast<int>(hue_degrees / HUE_BUCKET_DEGREES), color.lightness};
}

} // namespace

bool blend_tile_palette_less(const BlendTileData& lhs, const BlendTileData& rhs)
{
    // A tile without a color goes last of its size.
    const auto key = [](const BlendTileData& tile)
    {
        return std::make_tuple(
            tile.preset.extruder_ids_1based.size(),
            tile.perceptual_color.has_value() ? palette_sort_key(*tile.perceptual_color) :
                                                std::make_tuple(2, 0, 0.0),
            tile.candidate_index
        );
    };
    return key(lhs) < key(rhs);
}

BlendPresetSortFilter::BlendPresetSortFilter(FnExtruderEnabled is_extruder_enabled) :
    m_is_extruder_enabled(std::move(is_extruder_enabled))
{
    this->set_filter_fn(
        [this](const BlendTileData& tile) -> bool
        { return std::ranges::all_of(tile.preset.extruder_ids_1based, m_is_extruder_enabled); }
    );
    this->set_group_by_fn(
        [this](const BlendTileData& tile, std::unordered_set<size_t>& accepted_indexes) -> bool
        {
            if (!tile.perceptual_color.has_value()) {
                return true;
            }

            for (const size_t accepted_index : accepted_indexes) {
                const BlendTileData& accepted = this->source_model()->at(accepted_index);
                if (perceptual_distance(*tile.perceptual_color, *accepted.perceptual_color)
                    < MIN_DISTINCT_DELTA_E)
                {
                    return true;
                }
            }

            accepted_indexes.insert(tile.candidate_index);
            return false;
        }
    );
    this->set_sort_fn(blend_tile_palette_less);
}

} // namespace Slic3r::App::ColorMix
