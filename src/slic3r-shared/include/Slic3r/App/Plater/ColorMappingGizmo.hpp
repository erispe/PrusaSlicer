#pragma once

#include "Slic3r/App/Plater/ColorMappingDialog.hpp"
#include "Slic3r/App/Scene/IGizmo.hpp"
#include "Slic3r/Biz/IColorsChangedListener.hpp"

namespace Slic3r::Biz {
class ProjectInteractor;
} // namespace Slic3r::Biz

namespace Slic3r::App::Plater {

/**
 * @brief Tool to paint a model from the colors baked into its source file, see ColorMappingDialog.
 *
 * The tool has only its panel, it does not react to the mouse in the scene.
 */
class ColorMappingGizmo final : public Scene::IToolGizmo, public Biz::IColorsChangedListener
{
public:
    explicit ColorMappingGizmo(Biz::ProjectInteractor& project_interactor);
    ~ColorMappingGizmo() override;

    Scene::GizmoActivationState on_mouse(Scene::GizmoEventContext& ctx, bool only_active) override;

    void on_activated() override;
    void on_deactivated() override;

    void register_commands(Platform::CommandRegistry& registry) override {}

    Scene::ToolType type() const override;
    bool supports_printer(Domain::PrinterTechnology printer_technology) const override;
    bool enabled() const override;

    GizmoWindowPtr release_ui_window() override;

    void on_colors_changed(
        Domain::SelectionId project_id,
        Domain::SelectionId config_container_id,
        const std::vector<Domain::ColorRGB>& colors
    ) override;

private:
    Biz::ProjectInteractor& m_project_interactor;
    Yoga::Passthrough<ColorMappingDialog> m_dialog;
    bool m_active{false};
};

} // namespace Slic3r::App::Plater
