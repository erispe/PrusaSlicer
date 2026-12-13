#include "Slic3r/Biz/Algorithms/ColorMatch.hpp"

#include "Slic3r/Biz/Algorithms/VirtualExtruder.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace Slic3r::Biz::Algorithms::ColorMatch {

namespace {

double srgb_to_linear(double c)
{
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double lab_f(double t)
{
    constexpr double delta = 6.0 / 29.0;
    return t > delta * delta * delta ? std::cbrt(t) : t / (3.0 * delta * delta) + 4.0 / 29.0;
}

double lab_f_inverse(double t)
{
    constexpr double delta = 6.0 / 29.0;
    return t > delta ? t * t * t : 3.0 * delta * delta * (t - 4.0 / 29.0);
}

double linear_to_srgb(double c)
{
    c = std::clamp(c, 0.0, 1.0);
    return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
}

constexpr double WHITE_X = 0.95047;
constexpr double WHITE_Y = 1.0;
constexpr double WHITE_Z = 1.08883;

Domain::ColorRGB lab_to_srgb(const Lab& lab)
{
    const double fy = (lab.L + 16.0) / 116.0;
    const double fx = fy + lab.a / 500.0;
    const double fz = fy - lab.b / 200.0;
    const double x  = WHITE_X * lab_f_inverse(fx);
    const double y  = WHITE_Y * lab_f_inverse(fy);
    const double z  = WHITE_Z * lab_f_inverse(fz);
    const double r  =  3.2404542 * x - 1.5371385 * y - 0.4985314 * z;
    const double g  = -0.9692660 * x + 1.8760108 * y + 0.0415560 * z;
    const double b  =  0.0556434 * x - 0.2040259 * y + 1.0572252 * z;
    return Domain::ColorRGB(float(linear_to_srgb(r)), float(linear_to_srgb(g)), float(linear_to_srgb(b)));
}

std::uint32_t pack(const Domain::ColorRGB& c)
{
    auto q = [](float v) { return std::uint32_t(std::clamp(std::lround(v * 255.f), 0l, 255l)); };
    return (q(c.r()) << 16) | (q(c.g()) << 8) | q(c.b());
}

} // namespace

Lab srgb_to_lab(const Domain::ColorRGB& color)
{
    const double r = srgb_to_linear(color.r());
    const double g = srgb_to_linear(color.g());
    const double b = srgb_to_linear(color.b());
    const double x = 0.4124564 * r + 0.3575761 * g + 0.1804375 * b;
    const double y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    const double z = 0.0193339 * r + 0.1191920 * g + 0.9503041 * b;
    const double fx = lab_f(x / WHITE_X);
    const double fy = lab_f(y / WHITE_Y);
    const double fz = lab_f(z / WHITE_Z);
    return {float(116.0 * fy - 16.0), float(500.0 * (fx - fy)), float(200.0 * (fy - fz))};
}

float delta_e_2000(const Lab& first, const Lab& second)
{
    // Implementation follows Sharma, Wu, Dalal: "The CIEDE2000 Color-Difference Formula" (2005).
    auto rad = [](double deg) { return deg * std::numbers::pi / 180.0; };
    auto deg = [](double r) { return r * 180.0 / std::numbers::pi; };

    const double L1 = first.L, a1 = first.a, b1 = first.b;
    const double L2 = second.L, a2 = second.a, b2 = second.b;

    const double C1 = std::hypot(a1, b1);
    const double C2 = std::hypot(a2, b2);
    const double C_mean = (C1 + C2) / 2.0;
    const double C_mean7 = std::pow(C_mean, 7.0);
    const double G = 0.5 * (1.0 - std::sqrt(C_mean7 / (C_mean7 + std::pow(25.0, 7.0))));

    const double a1p = (1.0 + G) * a1;
    const double a2p = (1.0 + G) * a2;
    const double C1p = std::hypot(a1p, b1);
    const double C2p = std::hypot(a2p, b2);

    auto hue = [&](double b, double ap) {
        if (b == 0.0 && ap == 0.0)
            return 0.0;
        double h = deg(std::atan2(b, ap));
        return h < 0.0 ? h + 360.0 : h;
    };
    const double h1p = hue(b1, a1p);
    const double h2p = hue(b2, a2p);

    const double dLp = L2 - L1;
    const double dCp = C2p - C1p;
    double dhp = 0.0;
    if (C1p * C2p != 0.0) {
        dhp = h2p - h1p;
        if (dhp > 180.0)
            dhp -= 360.0;
        else if (dhp < -180.0)
            dhp += 360.0;
    }
    const double dHp = 2.0 * std::sqrt(C1p * C2p) * std::sin(rad(dhp) / 2.0);

    const double Lp_mean = (L1 + L2) / 2.0;
    const double Cp_mean = (C1p + C2p) / 2.0;
    double hp_mean = h1p + h2p;
    if (C1p * C2p != 0.0) {
        if (std::abs(h1p - h2p) <= 180.0)
            hp_mean = (h1p + h2p) / 2.0;
        else if (h1p + h2p < 360.0)
            hp_mean = (h1p + h2p + 360.0) / 2.0;
        else
            hp_mean = (h1p + h2p - 360.0) / 2.0;
    }

    const double T = 1.0 - 0.17 * std::cos(rad(hp_mean - 30.0)) + 0.24 * std::cos(rad(2.0 * hp_mean)) +
                     0.32 * std::cos(rad(3.0 * hp_mean + 6.0)) - 0.20 * std::cos(rad(4.0 * hp_mean - 63.0));
    const double d_theta = 30.0 * std::exp(-std::pow((hp_mean - 275.0) / 25.0, 2.0));
    const double Cp_mean7 = std::pow(Cp_mean, 7.0);
    const double R_C = 2.0 * std::sqrt(Cp_mean7 / (Cp_mean7 + std::pow(25.0, 7.0)));
    const double S_L = 1.0 + 0.015 * std::pow(Lp_mean - 50.0, 2.0) / std::sqrt(20.0 + std::pow(Lp_mean - 50.0, 2.0));
    const double S_C = 1.0 + 0.045 * Cp_mean;
    const double S_H = 1.0 + 0.015 * Cp_mean * T;
    const double R_T = -std::sin(rad(2.0 * d_theta)) * R_C;

    const double tl = dLp / S_L;
    const double tc = dCp / S_C;
    const double th = dHp / S_H;
    return float(std::sqrt(tl * tl + tc * tc + th * th + R_T * tc * th));
}

std::vector<PaletteEntry> build_palette(
    const std::vector<Domain::ColorRGB>& physical_colors_0based,
    const Domain::VirtualExtruders& virtual_extruders,
    const std::optional<std::vector<unsigned int>>& selected_ids
)
{
    auto is_selected = [&](unsigned int id) {
        return ! selected_ids || std::find(selected_ids->begin(), selected_ids->end(), id) != selected_ids->end();
    };

    std::vector<PaletteEntry> palette;
    for (size_t i = 0; i < physical_colors_0based.size(); ++i) {
        const unsigned int id = unsigned(i + 1);
        if (is_selected(id))
            palette.push_back({id, physical_colors_0based[i]});
    }

    // Virtual extruders in id order, so the tie-break between equal colors is stable.
    Domain::VirtualExtruders sorted = virtual_extruders;
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    for (const Domain::VirtualExtruder& virtual_extruder : sorted) {
        if (! is_selected(virtual_extruder.id))
            continue;
        if (auto color = VirtualExtruder::effective_color(virtual_extruder, physical_colors_0based))
            palette.push_back({virtual_extruder.id, *color});
    }
    return palette;
}

tl::expected<PalettePlan, std::string> plan_palette(
    const std::vector<Domain::ColorRGB>& physical_colors_0based,
    const Domain::VirtualExtruders& existing_virtual_extruders,
    const std::optional<std::vector<unsigned int>>& selected_ids,
    const std::vector<VirtualExtruderPresets::BlendPreset>& new_blends,
    unsigned int first_free_id,
    const std::set<unsigned int>& reserved_ids
)
{
    PalettePlan plan;
    plan.palette = build_palette(physical_colors_0based, existing_virtual_extruders, selected_ids);

    auto in_palette = [&](unsigned int id) {
        return std::any_of(plan.palette.begin(), plan.palette.end(),
                           [id](const PaletteEntry& entry) { return entry.extruder_id == id; });
    };

    std::set<unsigned int> taken = reserved_ids;
    for (const Domain::VirtualExtruder& existing : existing_virtual_extruders)
        taken.insert(existing.id);
    unsigned int next_id = first_free_id;

    for (const VirtualExtruderPresets::BlendPreset& blend : new_blends) {
        // A blend the project already has is used through the existing virtual extruder.
        const auto existing = std::find_if(existing_virtual_extruders.begin(), existing_virtual_extruders.end(),
            [&](const Domain::VirtualExtruder& v) { return VirtualExtruderPresets::is_same_blend(v, blend); });
        if (existing != existing_virtual_extruders.end()) {
            if (! in_palette(existing->id)) {
                if (auto color = VirtualExtruder::effective_color(*existing, physical_colors_0based))
                    plan.palette.push_back({existing->id, *color});
            }
            continue;
        }

        // The same blend listed twice is added once.
        const bool duplicate = std::any_of(plan.new_virtual_extruders.begin(), plan.new_virtual_extruders.end(),
            [&](const Domain::VirtualExtruder& v) { return VirtualExtruderPresets::is_same_blend(v, blend); });
        if (duplicate)
            continue;

        while (taken.contains(next_id))
            ++next_id;
        if (next_id > MAX_PAINTABLE_EXTRUDER_ID)
            return tl::make_unexpected(std::string("Too many extruders: painting can only use extruder numbers up to 254."));

        Domain::VirtualExtruder virtual_extruder = VirtualExtruderPresets::make_virtual_extruder(next_id, blend);
        taken.insert(next_id);
        if (auto color = VirtualExtruder::effective_color(virtual_extruder, physical_colors_0based)) {
            plan.palette.push_back({next_id, *color});
            plan.new_virtual_extruders.push_back(std::move(virtual_extruder));
        }
    }
    return plan;
}

std::vector<unsigned int> palette_ids_for_physical_choice(
    const std::vector<unsigned int>& chosen_physical_ids_1based,
    const Domain::VirtualExtruders& virtual_extruders
)
{
    const std::set<unsigned int> chosen(chosen_physical_ids_1based.begin(), chosen_physical_ids_1based.end());
    std::vector<unsigned int> ids(chosen.begin(), chosen.end());
    for (const Domain::VirtualExtruder& virtual_extruder : virtual_extruders) {
        const std::vector<unsigned int> needed =
            VirtualExtruder::expand_virtual_extruders_1based({virtual_extruder.id}, virtual_extruders);
        const bool all_chosen = ! needed.empty()
            && std::all_of(needed.begin(), needed.end(), [&](unsigned int id) { return chosen.contains(id); });
        if (all_chosen)
            ids.push_back(virtual_extruder.id);
    }
    return ids;
}

Domain::VirtualExtruders used_new_virtual_extruders(
    const PalettePlan& plan,
    const std::map<unsigned int, size_t>& leaves_per_extruder
)
{
    Domain::VirtualExtruders used;
    for (const Domain::VirtualExtruder& virtual_extruder : plan.new_virtual_extruders) {
        if (const auto it = leaves_per_extruder.find(virtual_extruder.id);
            it != leaves_per_extruder.end() && it->second > 0)
            used.push_back(virtual_extruder);
    }
    return used;
}

ColorMapper::ColorMapper(std::vector<PaletteEntry> palette) : m_palette(std::move(palette))
{
    assert(! m_palette.empty());
    m_palette_lab.reserve(m_palette.size());
    for (const PaletteEntry& entry : m_palette)
        m_palette_lab.push_back(srgb_to_lab(entry.color));
}

unsigned int ColorMapper::nearest_lab(const Lab& lab) const
{
    unsigned int best_id = 0;
    float        best    = std::numeric_limits<float>::max();
    for (size_t i = 0; i < m_palette.size(); ++i) {
        const float d = delta_e_2000(lab, m_palette_lab[i]);
        if (d < best) {
            best    = d;
            best_id = m_palette[i].extruder_id;
        }
    }
    return best_id;
}

unsigned int ColorMapper::nearest(const Domain::ColorRGB& color) const
{
    if (m_palette.empty())
        return 0;
    const std::uint32_t key = pack(color);
    if (auto it = m_cache.find(key); it != m_cache.end())
        return it->second;
    const unsigned int id = nearest_lab(srgb_to_lab(color));
    m_cache.emplace(key, id);
    return id;
}

unsigned int ColorMapper::nearest_for_lab(const Lab& lab) const
{
    return this->nearest(lab_to_srgb(lab));
}

unsigned int ColorMapper::nearest_for_triangle(const std::array<Domain::ColorRGB, 3>& corners) const
{
    if (m_palette.empty())
        return 0;
    if (corners[0] == corners[1] && corners[1] == corners[2])
        return nearest(corners[0]);

    Lab avg;
    for (const auto& c : corners) {
        const Lab lab = srgb_to_lab(c);
        avg.L += lab.L / 3.f;
        avg.a += lab.a / 3.f;
        avg.b += lab.b / 3.f;
    }
    // Look up through the quantized color of the averaged Lab, so that triangles with similar averages share a cache entry.
    return nearest(lab_to_srgb(avg));
}

} // namespace Slic3r::Biz::Algorithms::ColorMatch
