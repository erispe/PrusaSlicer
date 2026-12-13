#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Slic3r/Biz/Algorithms/ColorMatch.hpp"

using namespace Slic3r;
using namespace Slic3r::Biz::Algorithms::ColorMatch;
using Catch::Approx;
using Domain::ColorRGB;

namespace {
ColorRGB rgb8(unsigned char r, unsigned char g, unsigned char b) { return ColorRGB(r, g, b); }
}

SCENARIO("Converting sRGB to Lab", "[colormatch]")
{
    THEN("white and black are at the ends of the lightness axis")
    {
        const Lab white = srgb_to_lab(ColorRGB::WHITE());
        REQUIRE(white.L == Approx(100.f).margin(0.05));
        REQUIRE(white.a == Approx(0.f).margin(0.05));
        REQUIRE(white.b == Approx(0.f).margin(0.05));
        REQUIRE(srgb_to_lab(ColorRGB::BLACK()).L == Approx(0.f).margin(0.01));
    }
    THEN("saturated red matches the known value")
    {
        const Lab red = srgb_to_lab(ColorRGB::RED());
        REQUIRE(red.L == Approx(53.24f).margin(0.1));
        REQUIRE(red.a == Approx(80.09f).margin(0.15));
        REQUIRE(red.b == Approx(67.20f).margin(0.15));
    }
}

SCENARIO("CIEDE2000 matches the reference data of Sharma et al.", "[colormatch]")
{
    struct Pair { Lab a, b; float expected; };
    const Pair pairs[] = {
        {{50.0000f, 2.6772f, -79.7751f}, {50.0000f, 0.0000f, -82.7485f}, 2.0425f},
        {{50.0000f, 3.1571f, -77.2803f}, {50.0000f, 0.0000f, -82.7485f}, 2.8615f},
        {{50.0000f, 2.8361f, -74.0200f}, {50.0000f, 0.0000f, -82.7485f}, 3.4412f},
        {{50.0000f, 2.5000f, 0.0000f},   {50.0000f, 0.0000f, -2.5000f},  4.3065f},
        {{50.0000f, 2.5000f, 0.0000f},   {73.0000f, 25.0000f, -18.0000f}, 27.1492f},
        {{50.0000f, 2.5000f, 0.0000f},   {61.0000f, -5.0000f, 29.0000f},  22.8977f},
        {{60.2574f, -34.0099f, 36.2677f}, {60.4626f, -34.1751f, 39.4387f}, 1.2644f},
        {{2.0776f, 0.0795f, -1.1350f},   {0.9033f, -0.0636f, -0.5514f},   0.9082f},
    };
    for (const auto& p : pairs) {
        REQUIRE(delta_e_2000(p.a, p.b) == Approx(p.expected).margin(0.002));
        // The difference is symmetric.
        REQUIRE(delta_e_2000(p.b, p.a) == Approx(p.expected).margin(0.002));
    }
    THEN("identical colors have no difference")
    {
        REQUIRE(delta_e_2000({40.f, 10.f, -20.f}, {40.f, 10.f, -20.f}) == 0.f);
    }
}

SCENARIO("Mapping colors to the closest palette entry", "[colormatch]")
{
    GIVEN("a palette with non-contiguous extruder ids")
    {
        ColorMapper mapper({
            {3, ColorRGB::RED()},
            {7, ColorRGB::GREEN()},
            {9, ColorRGB::BLUE()},
            {12, ColorRGB::WHITE()},
            {15, ColorRGB::BLACK()},
        });

        THEN("exact colors map to their entry")
        {
            REQUIRE(mapper.nearest(ColorRGB::RED()) == 3);
            REQUIRE(mapper.nearest(ColorRGB::GREEN()) == 7);
            REQUIRE(mapper.nearest(ColorRGB::BLUE()) == 9);
            REQUIRE(mapper.nearest(ColorRGB::WHITE()) == 12);
            REQUIRE(mapper.nearest(ColorRGB::BLACK()) == 15);
        }
        THEN("near colors map to the perceptually closest entry")
        {
            REQUIRE(mapper.nearest(rgb8(200, 30, 30)) == 3);
            REQUIRE(mapper.nearest(rgb8(30, 200, 40)) == 7);
            REQUIRE(mapper.nearest(rgb8(20, 20, 220)) == 9);
            REQUIRE(mapper.nearest(rgb8(240, 240, 235)) == 12);
            REQUIRE(mapper.nearest(rgb8(15, 12, 10)) == 15);
        }
        THEN("repeated lookups are consistent (cache)")
        {
            REQUIRE(mapper.nearest(rgb8(200, 30, 30)) == mapper.nearest(rgb8(200, 30, 30)));
        }
        THEN("a triangle is matched by the average of its corners")
        {
            REQUIRE(mapper.nearest_for_triangle({ColorRGB::RED(), ColorRGB::RED(), ColorRGB::RED()}) == 3);
            // Mostly white with one dark corner is still closer to white than to black.
            REQUIRE(mapper.nearest_for_triangle({ColorRGB::WHITE(), ColorRGB::WHITE(), ColorRGB::BLACK()}) == 12);
            REQUIRE(mapper.nearest_for_triangle({ColorRGB::BLACK(), ColorRGB::BLACK(), ColorRGB::WHITE()}) == 15);
        }
    }
    GIVEN("a palette of shades of one color")
    {
        ColorMapper mapper({{1, rgb8(255, 0, 0)}, {2, rgb8(120, 0, 0)}});
        THEN("lightness decides")
        {
            REQUIRE(mapper.nearest(rgb8(250, 10, 10)) == 1);
            REQUIRE(mapper.nearest(rgb8(110, 0, 0)) == 2);
        }
    }
    GIVEN("two identical palette entries")
    {
        ColorMapper mapper({{4, ColorRGB::RED()}, {2, ColorRGB::RED()}});
        THEN("the first one listed wins")
        {
            REQUIRE(mapper.nearest(ColorRGB::RED()) == 4);
        }
    }
}

#include "Slic3r/Biz/Algorithms/FacetsAnnotation.hpp"
#include "Slic3r/Biz/Algorithms/TriangleMesh.hpp"
#include "Slic3r/Biz/Algorithms/TriangleSelector.hpp"

SCENARIO("Painting facets with one state each", "[colormatch][painting]")
{
    using Domain::TriangleSelector::TriangleStateType;
    using Biz::Algorithms::TriangleSelector;

    GIVEN("a cube of twelve triangles")
    {
        std::vector<Domain::Vec3f> verts = {
            {0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1},
        };
        std::vector<Domain::Index3> faces = {
            {0, 3, 2}, {0, 2, 1}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
            {1, 2, 6}, {1, 6, 5}, {2, 3, 7}, {2, 7, 6}, {3, 0, 4}, {3, 4, 7},
        };
        const auto mesh = Biz::Algorithms::TriangleMesh::construct(verts, faces);

        WHEN("facets are painted with extruders 3, 7 and none")
        {
            std::vector<TriangleStateType> states(12, TriangleStateType::NONE);
            states[0] = states[1] = static_cast<TriangleStateType>(3);
            states[5] = static_cast<TriangleStateType>(7);
            const auto data = Biz::Algorithms::FacetsAnnotation::paint_facets(mesh, states);

            THEN("the painting round-trips through a selector, without any triangle splitting")
            {
                TriangleSelector selector(mesh);
                selector.deserialize(data, false);
                REQUIRE(selector.num_facets(static_cast<TriangleStateType>(3)) == 2);
                REQUIRE(selector.num_facets(static_cast<TriangleStateType>(7)) == 1);
                REQUIRE(selector.num_facets(TriangleStateType::NONE) == 9);
                REQUIRE(data.used_states.size() > 7);
                REQUIRE(data.used_states[3]);
                REQUIRE(data.used_states[7]);
            }
        }
        WHEN("nothing is painted")
        {
            const auto data = Biz::Algorithms::FacetsAnnotation::paint_facets(
                mesh, std::vector<TriangleStateType>(12, TriangleStateType::NONE));
            THEN("the data is empty") { REQUIRE(data.triangles_to_split.empty()); }
        }
    }
}

SCENARIO("Building the palette from physical and virtual extruders", "[colormatch][palette]")
{
    const std::vector<ColorRGB> physical = {ColorRGB::RED(), ColorRGB::BLUE(), ColorRGB::WHITE()};

    Domain::VirtualExtruder colored;
    colored.id    = 4;
    colored.color = "#00FF00";
    colored.components = {{1, 0.5}, {2, 0.5}};

    Domain::VirtualExtruder blend;
    blend.id         = 5;
    blend.components = {{1, 0.5}, {3, 0.5}};

    GIVEN("no selection")
    {
        const auto palette = build_palette(physical, {blend, colored});
        THEN("all physical extruders come first, then the virtual ones by id")
        {
            REQUIRE(palette.size() == 5);
            REQUIRE(palette[0].extruder_id == 1);
            REQUIRE(palette[2].extruder_id == 3);
            REQUIRE(palette[3].extruder_id == 4);
            REQUIRE(palette[4].extruder_id == 5);
        }
        THEN("a virtual extruder uses its assigned color, or the blend of its components")
        {
            REQUIRE(palette[3].color == ColorRGB(0.f, 1.f, 0.f));
            // Red mixed with white is a pink: more red than blue/green, and not pure white or pure red.
            REQUIRE(palette[4].color.r() > palette[4].color.g());
            REQUIRE(palette[4].color.g() > 0.1f);
        }
    }
    GIVEN("a selection of extruders")
    {
        const auto palette = build_palette(physical, {blend, colored}, std::vector<unsigned int>{2, 5});
        THEN("only the selected ones are included, whether physical or virtual")
        {
            REQUIRE(palette.size() == 2);
            REQUIRE(palette[0].extruder_id == 2);
            REQUIRE(palette[1].extruder_id == 5);
        }
    }
    GIVEN("a selected virtual extruder that references a missing physical extruder")
    {
        Domain::VirtualExtruder broken;
        broken.id         = 6;
        broken.components = {{9, 1.0}, {10, 1.0}};
        const auto palette = build_palette(physical, {broken}, std::vector<unsigned int>{6});
        THEN("it is left out") { REQUIRE(palette.empty()); }
    }
}

SCENARIO("Painting facets by colors that vary across them", "[colormatch][painting]")
{
    using Domain::TriangleSelector::TriangleStateType;
    using Biz::Algorithms::TriangleSelector;
    using Biz::Algorithms::FacetsAnnotation::paint_facets_by_colors;

    // One right triangle with legs of 10 mm.
    std::vector<Domain::Vec3f> verts = {{0, 0, 0}, {10, 0, 0}, {0, 10, 0}};
    std::vector<Domain::Index3> faces = {{0, 1, 2}};
    const auto mesh = Biz::Algorithms::TriangleMesh::construct(verts, faces);
    ColorMapper mapper({{1, ColorRGB::RED()}, {2, ColorRGB::BLUE()}});

    auto area_of = [&](const auto& its) {
        double area = 0;
        for (const auto& f : its.indices)
            area += 0.5 * (its.vertices[f[1]] - its.vertices[f[0]]).cross(its.vertices[f[2]] - its.vertices[f[0]]).norm();
        return area;
    };

    GIVEN("a facet with one color at all corners")
    {
        const auto result = paint_facets_by_colors(
            mesh, {std::array<ColorRGB, 3>{ColorRGB::RED(), ColorRGB::RED(), ColorRGB::RED()}}, mapper, 0.5f);
        THEN("it becomes a single painted triangle, without splitting")
        {
            REQUIRE(result.leaves_per_extruder.size() == 1);
            REQUIRE(result.leaves_per_extruder.at(1) == 1);
        }
    }
    GIVEN("a facet whose colors change from red to blue")
    {
        const auto result = paint_facets_by_colors(
            mesh, {std::array<ColorRGB, 3>{ColorRGB::RED(), ColorRGB::RED(), ColorRGB::BLUE()}}, mapper, 0.5f);
        THEN("it is split into red and blue parts that together cover the facet")
        {
            REQUIRE(result.leaves_per_extruder.contains(1));
            REQUIRE(result.leaves_per_extruder.contains(2));
            REQUIRE(result.leaves_per_extruder.size() == 2);

            TriangleSelector selector(mesh);
            selector.deserialize(result.data, false);
            const double red  = area_of(selector.get_facets(static_cast<TriangleStateType>(1)));
            const double blue = area_of(selector.get_facets(static_cast<TriangleStateType>(2)));
            REQUIRE(red + blue == Approx(50.0).margin(0.01));
            // The color of the third corner dominates the area nearest to it, so both parts are substantial.
            REQUIRE(red > 10.0);
            REQUIRE(blue > 10.0);
        }
        THEN("a finer limit gives a finer border, never fewer leaves")
        {
            const auto fine = paint_facets_by_colors(
                mesh, {std::array<ColorRGB, 3>{ColorRGB::RED(), ColorRGB::RED(), ColorRGB::BLUE()}}, mapper, 0.1f);
            size_t coarse_leaves = 0, fine_leaves = 0;
            for (auto& [id, n] : result.leaves_per_extruder) coarse_leaves += n;
            for (auto& [id, n] : fine.leaves_per_extruder) fine_leaves += n;
            REQUIRE(fine_leaves >= coarse_leaves);
        }
    }
    GIVEN("a facet without color")
    {
        const auto result = paint_facets_by_colors(mesh, {std::nullopt}, mapper, 0.5f);
        THEN("it stays unpainted") { REQUIRE(result.leaves_per_extruder.empty()); }
    }
}

SCENARIO("Planning a palette with blends that are not in the project yet", "[colormatch][palette]")
{
    using Biz::Algorithms::VirtualExtruderPresets::BlendPreset;
    const std::vector<ColorRGB> physical = {ColorRGB::RED(), ColorRGB::BLUE(), ColorRGB::WHITE(), ColorRGB::BLACK()};

    const BlendPreset red_white{{1, 3}, {50, 50}};
    const BlendPreset blue_white{{2, 3}, {50, 50}};
    const BlendPreset red_blue_white{{1, 2, 3}, {34, 33, 33}};

    GIVEN("no virtual extruders in the project")
    {
        const auto plan = plan_palette(physical, {}, std::nullopt, {red_white, blue_white}, 5, {});
        REQUIRE(plan.has_value());

        THEN("new blends get consecutive ids after the physical extruders and join the palette")
        {
            REQUIRE(plan->new_virtual_extruders.size() == 2);
            REQUIRE(plan->new_virtual_extruders[0].id == 5);
            REQUIRE(plan->new_virtual_extruders[1].id == 6);
            REQUIRE(plan->palette.size() == 6);
            REQUIRE(plan->palette[4].extruder_id == 5);
            REQUIRE(plan->palette[5].extruder_id == 6);
        }
        THEN("a blend has the components and the predicted color of its recipe")
        {
            const auto& blend = plan->new_virtual_extruders[0];
            REQUIRE(blend.components.size() == 2);
            REQUIRE(blend.components[0].extruder_id == 1);
            REQUIRE(blend.components[0].ratio == Approx(0.5));
            // Red mixed with white is lighter than red and not blue.
            REQUIRE(plan->palette[4].color.r() > plan->palette[4].color.b());
            REQUIRE(plan->palette[4].color.g() > 0.1f);
        }
    }
    GIVEN("reserved and existing ids")
    {
        Domain::VirtualExtruder existing;
        existing.id         = 6;
        existing.components = {{3, 0.5}, {4, 0.5}};
        const auto plan = plan_palette(physical, {existing}, std::nullopt, {red_white, blue_white}, 5, {5, 8});
        REQUIRE(plan.has_value());
        THEN("they are skipped")
        {
            REQUIRE(plan->new_virtual_extruders.size() == 2);
            REQUIRE(plan->new_virtual_extruders[0].id == 7);
            REQUIRE(plan->new_virtual_extruders[1].id == 9);
        }
    }
    GIVEN("a blend that the project has already")
    {
        Domain::VirtualExtruder existing;
        existing.id         = 5;
        existing.components = {{3, 0.5}, {1, 0.5}};  // red + white in another order
        const auto plan = plan_palette(physical, {existing}, std::vector<unsigned int>{1}, {red_white}, 6, {});
        REQUIRE(plan.has_value());
        THEN("no duplicate is created, the existing extruder is used")
        {
            REQUIRE(plan->new_virtual_extruders.empty());
            REQUIRE(plan->palette.size() == 2);  // physical 1 and the existing blend 5
            REQUIRE(plan->palette[1].extruder_id == 5);
        }
    }
    GIVEN("the same new blend listed twice")
    {
        const auto plan = plan_palette(physical, {}, std::nullopt, {red_white, red_white}, 5, {});
        REQUIRE(plan.has_value());
        THEN("it is added once") { REQUIRE(plan->new_virtual_extruders.size() == 1); }
    }
    GIVEN("only some physical extruders selected, as when excluding colors loaded on the printer")
    {
        const auto plan = plan_palette(physical, {}, std::vector<unsigned int>{3, 4}, {red_blue_white}, 5, {});
        REQUIRE(plan.has_value());
        THEN("excluded physical extruders are not in the palette, but blends keep their components")
        {
            REQUIRE(plan->palette.size() == 3);
            REQUIRE(plan->palette[0].extruder_id == 3);
            REQUIRE(plan->palette[1].extruder_id == 4);
            REQUIRE(plan->palette[2].extruder_id == 5);
        }
    }
    GIVEN("a plan where only one new blend ends up painted")
    {
        const auto plan = plan_palette(physical, {}, std::nullopt, {red_white, blue_white}, 5, {});
        REQUIRE(plan.has_value());
        const auto used = used_new_virtual_extruders(*plan, {{1, 100}, {6, 40}});
        THEN("only that blend is to be created")
        {
            REQUIRE(used.size() == 1);
            REQUIRE(used[0].id == 6);
        }
    }
    GIVEN("more blends than painting can number")
    {
        // 300 different three-color recipes.
        std::vector<BlendPreset> many;
        for (int a = 1; a < 40 && many.size() < 300; ++a)
            for (int b = 1; b < 40 && many.size() < 300; ++b)
                many.push_back({{1, 2, 3}, {a, b, 100 - a - b}});
        const auto plan = plan_palette(physical, {}, std::nullopt, many, 5, {});
        THEN("planning fails with an error instead of using ids that cannot be painted")
        {
            REQUIRE_FALSE(plan.has_value());
        }
    }
}

SCENARIO("Excluding physical extruders also excludes the blends that use them", "[colormatch][palette]")
{
    Domain::VirtualExtruder red_white;
    red_white.id         = 5;
    red_white.components = {{1, 0.5}, {3, 0.5}};
    Domain::VirtualExtruder blue_black;
    blue_black.id         = 6;
    blue_black.components = {{2, 0.5}, {4, 0.5}};
    Domain::VirtualExtruder red_black;
    red_black.id         = 7;
    red_black.components = {{1, 0.5}, {4, 0.5}};
    const Domain::VirtualExtruders blends{red_white, blue_black, red_black};

    REQUIRE(palette_ids_for_physical_choice({1, 3}, blends) == std::vector<unsigned int>{1, 3, 5});
    REQUIRE(palette_ids_for_physical_choice({1, 2, 3, 4}, blends) == std::vector<unsigned int>{1, 2, 3, 4, 5, 6, 7});
    REQUIRE(palette_ids_for_physical_choice({2}, blends) == std::vector<unsigned int>{2});
    REQUIRE(palette_ids_for_physical_choice({}, blends).empty());
}
