#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Slic3r/App/Plater/ThumbnailImageGenerator.hpp"
#include "Slic3r/App/Platform/StdMainThreadDispatcher.hpp"
#include "Slic3r/Biz/Algorithms/BoundingBox.hpp"
#include "Slic3r/Biz/Algorithms/TriangleMesh.hpp"
#include "Slic3r/Biz/Format/OBJ.hpp"
#include "Slic3r/Biz/Format/STL.hpp"
#include "Slic3r/Biz/ProjectInteractor.hpp"
#include "Slic3r/Biz/Scene/SceneInteractor.hpp"
#include "Slic3r/Biz/VolumeReloadLogic.hpp"
#include "Slic3r/Directories.hpp"
#include "Slic3r/TestUtils/AppInstanceMessageHandlerScope.hpp"
#include "Slic3r/TestUtils/JobManagerScope.hpp"
#include "Slic3r/TestUtils/ScopedThreadDispatcher.hpp"
#include "Slic3r/TestUtils/TestData.hpp"

#include <boost/filesystem/operations.hpp>
#include <fmt/format.h>
#include <fstream>

using Slic3r::App::Plater::ThumbnailImageGenerator;
using Slic3r::App::Platform::StdMainThreadDispatcher;
using Slic3r::Biz::ProjectInteractor;
using Slic3r::Biz::Preset::IO::BundlePaths;
using Slic3r::Biz::Scene::SceneInteractor;
using Slic3r::Biz::VolumeReloadLogic::ReloadFromDiskResult;
using Slic3r::Domain::ElementRefs;
using Slic3r::Domain::ModelObject;
using Slic3r::Domain::ModelVolume;
using Slic3r::Domain::TriangleMesh;
using Slic3r::Domain::Vec3d;
using Slic3r::Domain::Vec3f;
using Slic3r::Domain::Workbench;

using Slic3r::set_data_dir;
using Slic3r::Biz::store_stl;
using Slic3r::Biz::Algorithms::BoundingBox::sizes;
using Slic3r::Biz::Algorithms::TriangleMesh::make_cube;
using Slic3r::Biz::VolumeReloadLogic::reload_selection;

namespace fs = boost::filesystem;

struct VolumeReloadLogicFixture
{
    VolumeReloadLogicFixture()
    {
        set_data_dir(Tests::get_datadir().string());

        project_interactor.preset_interactor().load_preset_bundle(
            BundlePaths::make_test_runtime(Tests::get_datadir())
        );
        project_interactor.new_project();
    }

    ~VolumeReloadLogicFixture()
    {
        fs::remove(source_file_path);
    }

    Workbench workbench;

    StdMainThreadDispatcher dispatcher;
    Tests::AppInstanceMessageHandlerScope app_instance_message_handler_scope{dispatcher};
    Tests::JobManagerScope job_manager_scope{dispatcher};
    ThumbnailImageGenerator thumbnail_image_generator;
    ProjectInteractor project_interactor{workbench, dispatcher, thumbnail_image_generator};
    SceneInteractor& scene_interactor{project_interactor.scene_interactor()};
    Tests::ScopedThreadDispatcher thread_dispatcher{dispatcher};

    fs::path source_file_path{fs::temp_directory_path() / fs::unique_path("%%%%-%%%%-%%%%.stl")};
};

TEST_CASE_METHOD(
    VolumeReloadLogicFixture,
    "Reload from disk applies the unit conversion of the original import",
    "[VolumeReloadLogic]"
)
{
    ModelVolume::Source
        volume_source{.input_file = source_file_path.string(), .object_idx = 0, .volume_idx = 0};
    double millimeters_per_source_unit = 1.;

    SECTION("meters")
    {
        volume_source.is_converted_from_meters = true;
        millimeters_per_source_unit            = 1000.;
    }

    SECTION("inches")
    {
        volume_source.is_converted_from_inches = true;
        millimeters_per_source_unit            = 25.4;
    }

    const double cube_side_in_source_units = 0.05;
    const TriangleMesh source_mesh{
        make_cube(cube_side_in_source_units, cube_side_in_source_units, cube_side_in_source_units)
    };

    REQUIRE(store_stl(source_file_path.string(), source_mesh, true));

    TriangleMesh imported_mesh = source_mesh;
    imported_mesh.scale(static_cast<float>(millimeters_per_source_unit) * Vec3f::Ones());

    const ElementRefs instances = scene_interactor.new_object_from_mesh(
        std::move(imported_mesh),
        source_file_path.filename().string(),
        volume_source
    );
    REQUIRE(instances.size() == 1);

    const ReloadFromDiskResult result = reload_selection(
        [](const fs::path&) -> std::optional<fs::path> { return std::nullopt; },
        scene_interactor,
        nullptr
    );
    REQUIRE(result.failed_volume_names.empty());
    REQUIRE(result.changed_volume_count == 1);

    const ModelObject* object =
        project_interactor.selected_project().find_object_by_id(instances.front().object_id);
    REQUIRE(object != nullptr);

    const ModelVolume& reloaded_volume = *object->volumes.front();
    const Vec3d reloaded_size          = sizes(reloaded_volume.mesh().bounding_box());
    CHECK(
        reloaded_size.x() == Catch::Approx(cube_side_in_source_units * millimeters_per_source_unit)
    );
    CHECK(
        reloaded_volume.source.is_converted_from_meters == volume_source.is_converted_from_meters
    );
    CHECK(
        reloaded_volume.source.is_converted_from_inches == volume_source.is_converted_from_inches
    );
}

TEST_CASE_METHOD(
    VolumeReloadLogicFixture,
    "Reload from disk brings back the colors of an OBJ file",
    "[VolumeReloadLogic][obj]"
)
{
    // A cube of 10 mm whose corners at x = 0 are red and at x = 10 are blue.
    std::string obj;
    for (int i = 0; i < 8; ++i) {
        const bool far_side = (i == 1 || i == 2 || i == 5 || i == 6);
        obj += fmt::format(
            "v {} {} {} {}\n",
            far_side ? 10 : 0,
            (i == 2 || i == 3 || i == 6 || i == 7) ? 10 : 0,
            i >= 4 ? 10 : 0,
            far_side ? "0 0 1" : "1 0 0"
        );
    }
    obj += "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";

    const fs::path obj_path{fs::temp_directory_path() / fs::unique_path("%%%%-%%%%.obj")};
    std::ofstream(obj_path.string(), std::ios::binary) << obj;

    auto loaded = Slic3r::Biz::load_obj_with_colors(obj_path.string());
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->face_colors.size() == 12);

    ModelVolume::Source volume_source{.input_file = obj_path.string(), .object_idx = 0, .volume_idx = 0};
    const ElementRefs instances = scene_interactor.new_object_from_mesh(
        std::move(loaded->mesh),
        obj_path.filename().string(),
        volume_source
    );
    REQUIRE(instances.size() == 1);

    const ReloadFromDiskResult result = reload_selection(
        [](const fs::path&) -> std::optional<fs::path> { return std::nullopt; },
        scene_interactor,
        nullptr
    );
    REQUIRE(result.failed_volume_names.empty());
    REQUIRE(result.changed_volume_count == 1);

    THEN("the colors of the reloaded file are returned for the reloaded volume")
    {
        REQUIRE(result.volume_colors.size() == 1);
        const auto& colors = result.volume_colors.front();
        REQUIRE(colors.volume.object_id == instances.front().object_id);
        REQUIRE(colors.face_colors.size() == 12);
        REQUIRE(colors.face_colors.front().vertex.has_value());
        // A reloaded volume gets a new id, the colors have to point at the volume that exists now.
        REQUIRE(colors.volume.has_volume());
        REQUIRE(
            project_interactor.selected_project().find_volume_by_id(colors.volume.object_id, colors.volume.volume_id)
            != nullptr
        );
    }

    THEN("assigning them paints the volume again, when the printer has several extruders")
    {
        const auto& config_container = project_interactor.selected_config_container();
        const auto slot_count = config_container.selected_preset().hw_config.material_slot_count();
        const ModelObject* object =
            project_interactor.selected_project().find_object_by_id(instances.front().object_id);
        REQUIRE(object != nullptr);
        // Reloading the mesh dropped any painting.
        REQUIRE_FALSE(object->volumes.front()->is_mm_painted());

        if (slot_count >= 2) {
            project_interactor.assign_colors_to_volumes(
                project_interactor.selected_project_id(),
                project_interactor.selected_config_container_id(),
                result.volume_colors
            );
            REQUIRE(object->volumes.front()->is_mm_painted());
        } else {
            // The default test printer has a single extruder, so there is no palette to paint with.
            WARN("The test printer has fewer than two extruders, repainting was not checked");
        }
    }

    THEN("with several extruders, the chosen ones are used for painting")
    {
        auto& settings = project_interactor.project_settings_interactor();
        settings.set_colors_from_connect(
            project_interactor.selected_project_id(),
            project_interactor.selected_config_container_id(),
            {"#FF0000", "#0000FF", "#FFFFFF", "#000000"}
        );
        const auto colors = settings.get_colors(
            project_interactor.selected_project_id(),
            project_interactor.selected_config_container_id()
        );
        if (colors.size() >= 4) {
            // The user answers the question about the extruders with the first and the second.
            project_interactor.set_extruder_chooser(
                [](std::vector<ProjectInteractor::ExtruderOption> options,
                   ProjectInteractor::ExtruderChoiceDone done)
                {
                    REQUIRE(options.size() == 4);
                    done(std::vector<unsigned int>{1, 2});
                }
            );
            project_interactor.assign_colors_to_volumes(
                project_interactor.selected_project_id(),
                project_interactor.selected_config_container_id(),
                result.volume_colors
            );

            const ModelObject* object =
                project_interactor.selected_project().find_object_by_id(instances.front().object_id);
            REQUIRE(object != nullptr);
            CHECK(object->volumes.front()->is_mm_painted());
        } else {
            WARN("The test printer cannot have four extruder colors, painting was not checked");
        }
    }

    fs::remove(obj_path);
}

TEST_CASE_METHOD(
    VolumeReloadLogicFixture,
    "Painting the selection from its source file reports a missing kind of color",
    "[VolumeReloadLogic][obj]"
)
{
    // A tetrahedron with vertex colors and without a material.
    const std::string obj =
        "v 0 0 0 1 0 0\nv 10 0 0 0 1 0\nv 0 10 0 0 0 1\nv 0 0 10 1 1 1\n"
        "f 1 3 2\nf 1 2 4\nf 2 3 4\nf 3 1 4\n";
    const fs::path obj_path{fs::temp_directory_path() / fs::unique_path("%%%%-%%%%.obj")};
    std::ofstream(obj_path.string(), std::ios::binary) << obj;

    auto loaded = Slic3r::Biz::load_obj_with_colors(obj_path.string());
    REQUIRE(loaded.has_value());

    ModelVolume::Source volume_source{.input_file = obj_path.string(), .object_idx = 0, .volume_idx = 0};
    const ElementRefs instances = scene_interactor.new_object_from_mesh(
        std::move(loaded->mesh),
        obj_path.filename().string(),
        volume_source
    );
    REQUIRE(instances.size() == 1);
    scene_interactor.set_object_selection(
        Slic3r::Biz::Scene::ObjectSelection{Slic3r::Biz::Scene::SelectionMode::Instance, instances}
    );

    const ElementRefs volumes = project_interactor.selected_volumes_with_source_file();
    REQUIRE(volumes.size() == 1);
    CHECK(volumes.front().object_id == instances.front().object_id);

    const ModelObject* object =
        project_interactor.selected_project().find_object_by_id(instances.front().object_id);
    REQUIRE(object != nullptr);

    // The file has no material, so nothing is painted from it.
    CHECK(
        project_interactor.apply_model_colors_from_files(
            project_interactor.selected_project_id(),
            project_interactor.selected_config_container_id(),
            volumes,
            Slic3r::Biz::ObjColorSource::Material,
            {1, 2},
            {}
        ) == 0
    );
    CHECK_FALSE(object->volumes.front()->is_mm_painted());

    // The test printer has one extruder, so there is not enough to choose from, but it must not crash.
    CHECK(
        project_interactor.apply_model_colors_from_files(
            project_interactor.selected_project_id(),
            project_interactor.selected_config_container_id(),
            volumes,
            Slic3r::Biz::ObjColorSource::Vertex,
            {1},
            {}
        ) == 0
    );

    fs::remove(obj_path);
}
