#include "Slic3r/App/Plater/ColorMappingGizmo.hpp"

#include "Slic3r/Biz/ProjectInteractor.hpp"

namespace Slic3r::App::Plater {

ColorMappingGizmo::ColorMappingGizmo(Biz::ProjectInteractor& project_interactor) :
    m_project_interactor(project_interactor),
    m_dialog(std::make_unique<ColorMappingDialog>(project_interactor))
{
    m_project_interactor.project_settings_interactor().add_listener<Biz::IColorsChangedListener>(this);
}

ColorMappingGizmo::~ColorMappingGizmo()
{
    m_project_interactor.project_settings_interactor().remove_listener<Biz::IColorsChangedListener>(this);
}

Scene::GizmoActivationState ColorMappingGizmo::on_mouse(Scene::GizmoEventContext&, bool)
{
    return Scene::GizmoActivationState::Inactive;
}

void ColorMappingGizmo::on_activated()
{
    m_active = true;
    // The printer, its extruders and the selection may have changed since the panel was last open.
    m_dialog->refresh();
}

void ColorMappingGizmo::on_deactivated()
{
    m_active = false;
}

Scene::ToolType ColorMappingGizmo::type() const
{
    return Scene::ToolType::ColorMappingGizmo;
}

bool ColorMappingGizmo::supports_printer(Domain::PrinterTechnology printer_technology) const
{
    return printer_technology == Domain::PrinterTechnology::FFF;
}

bool ColorMappingGizmo::enabled() const
{
    return true;
}

GizmoWindowPtr ColorMappingGizmo::release_ui_window()
{
    return m_dialog.release();
}

void ColorMappingGizmo::on_colors_changed(
    Domain::SelectionId,
    Domain::SelectionId,
    const std::vector<Domain::ColorRGB>&
)
{
    if (m_active) {
        m_dialog->refresh();
    }
}

} // namespace Slic3r::App::Plater
