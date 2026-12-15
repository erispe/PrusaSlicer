#include "Slic3r/App/Plater/ColorMappingDialog.hpp"

#include "Slic3r/App/ColorMix/BlendPresetSortFilter.hpp"
#include "Slic3r/App/ColorMix/ColorMixUtils.hpp"
#include "Slic3r/App/Yoga/LayoutButton.hpp"
#include "Slic3r/App/Yoga/ScrollArea.hpp"
#include "Slic3r/App/Yoga/Text.hpp"
#include "Slic3r/App/Yoga/ToggleButton.hpp"
#include "Slic3r/Biz/Algorithms/Color.hpp"
#include "Slic3r/Biz/I18N/I18N.hpp"
#include "Slic3r/Biz/ProjectInteractor.hpp"
#include "Slic3r/Domain/ConfigContainer.hpp"
#include "Slic3r/Domain/Preset/SelectedPresetConfigPack.hpp"

#include <fmt/format.h>

#include <algorithm>

using namespace Slic3r::Biz;
using namespace Slic3r::App::Yoga;

namespace Slic3r::App::Plater {

using ColorMix::BlendRecipeTile;
using ColorMix::BlendTileData;
using ColorMix::ExtruderFilterData;
namespace VirtualExtruderPresets = Biz::Algorithms::VirtualExtruderPresets;

namespace {
const std::string FALLBACK_COLOR{"#808080"};
constexpr unsigned int MAX_SHOWN_BLENDS = 600;
} // namespace

ColorMappingDialog::ColorMappingDialog(Biz::ProjectInteractor& project_interactor) :
    GizmoWindow(),
    m_project_interactor(project_interactor),
    m_extruders(std::make_shared<Biz::ObservableList<ExtruderFilterData>>()),
    m_blend_tiles(std::make_shared<Biz::ObservableList<BlendTileData>>())
{
    set_object_name("ColorMappingDialog");
    content()->set_orientation(Orientation::Vertical);
    content()->set_gap(8_fpx);
    content()->set_padding({15_fpx, 10_fpx, 15_fpx, 10_fpx});

    Text* intro = content()->emplace_back<Text>(
        _u8L("Paint the selected model from the colors in its file. Toggle the extruders that may be used, "
             "and pick blends to offer as well.")
    );
    intro->set_wrap_mode(Text::WrapMode::Wrap);
    intro->set_flex_shrink(0);

    content()->emplace_back<Text>(_u8L("Extruders"), Render::ImguiFontType::Bold)->set_flex_shrink(0);

    const auto extruder_toggled = [this](const size_t index) { this->on_extruder_toggled(index); };
    m_extruder_list_view = content()->emplace_back<ExtruderListView>(ExtruderListViewFactory{extruder_toggled});
    m_extruder_list_view->set_orientation(Orientation::Horizontal);
    m_extruder_list_view->set_flex_wrap(YGWrapWrap);
    m_extruder_list_view->set_gap(4_fpx);
    m_extruder_list_view->set_flex_shrink(0);
    m_extruder_list_view->set_source_list(m_extruders.get());

    content()->emplace_back<Text>(_u8L("Blends"), Render::ImguiFontType::Bold)->set_flex_shrink(0);
    Text* blends_hint = content()->emplace_back<Text>(
        _u8L("A ring marks the blends in the palette. Click a blend to add it or leave it out. New blends are only "
             "created in the project if something is painted with them.")
    );
    blends_hint->set_wrap_mode(Text::WrapMode::Wrap);
    blends_hint->set_flex_shrink(0);

    Item* all_buttons = content()->emplace_back<Item>();
    all_buttons->set_orientation(Orientation::Horizontal);
    all_buttons->set_gap(6_fpx);
    all_buttons->set_flex_shrink(0);
    const Paddings small_padding(10_fpx, 4_fpx);
    LayoutButton* enable_all = all_buttons->emplace_back<LayoutButton>(_u8L("Enable all"));
    enable_all->set_content_padding(small_padding);
    enable_all->callbacks().action = [this]() { this->set_all_blends(true); };
    LayoutButton* disable_all = all_buttons->emplace_back<LayoutButton>(_u8L("Disable all"));
    disable_all->set_content_padding(small_padding);
    disable_all->callbacks().action = [this]() { this->set_all_blends(false); };

    ScrollArea* blends_scroll = content()->emplace_back<ScrollArea>();
    blends_scroll->set_flex_grow(1.f);
    blends_scroll->set_min_height(0);
    blends_scroll->set_orientation(Orientation::Vertical);

    const auto blend_clicked = [this](const size_t index) { this->on_blend_clicked(index); };
    m_blend_list_view = blends_scroll->emplace_back<BlendListView>(BlendListViewFactory{blend_clicked});
    m_blend_list_view->set_orientation(Orientation::Horizontal);
    m_blend_list_view->set_flex_wrap(YGWrapWrap);
    m_blend_list_view->set_gap(6_fpx);
    m_blend_list_view->set_flex_shrink(0);
    m_blend_list_view->set_source_list(m_blend_tiles.get());

    m_blends_empty_hint = blends_scroll->emplace_back<Text>(
        _u8L("No blends can be made of the toggled extruders. Blends pair up filaments of the same type.")
    );
    m_blends_empty_hint->set_wrap_mode(Text::WrapMode::Wrap);
    m_blends_empty_hint->set_visible(false);

    m_selection_info = content()->emplace_back<Text>(std::string{});
    m_selection_info->set_wrap_mode(Text::WrapMode::Wrap);
    m_selection_info->set_flex_shrink(0);

    m_auto_reapply = content()->emplace_back<ToggleButton>(
        _u8L("Re-apply when the colors are toggled"),
        _u8L("Paints the model again with the last \"Apply from\" choice whenever an extruder is toggled or a blend is "
             "added or left out. The model does not have to stay selected, the panel remembers it until another "
             "model is selected.")
    );
    m_auto_reapply->set_flex_shrink(0);

    const Paddings button_padding(15_fpx, 6_fpx);
    LayoutButton* vertex_button = content()->emplace_back<LayoutButton>(_u8L("Apply from Vertex Colors"));
    vertex_button->set_content_padding(button_padding);
    vertex_button->set_flex_shrink(0);
    vertex_button->callbacks().action = [this]() { this->apply(ObjColorSource::Vertex); };

    LayoutButton* material_button = content()->emplace_back<LayoutButton>(_u8L("Apply from Material Colors"));
    material_button->set_content_padding(button_padding);
    material_button->set_flex_shrink(0);
    material_button->callbacks().action = [this]() { this->apply(ObjColorSource::Material); };

    this->refresh();
}

ColorMappingDialog::~ColorMappingDialog()
{
    // The lists are destroyed before the list views of the base class, which must not use them any more.
    m_extruder_list_view->set_source_list(static_cast<Biz::IObservableList<ExtruderFilterData>*>(nullptr));
    m_blend_list_view->set_source_list(static_cast<Biz::IObservableList<BlendTileData>*>(nullptr));
}

void ColorMappingDialog::refresh()
{
    m_reapply_pending = false;
    const Domain::SelectionId config_container_id = m_project_interactor.selected_config_container_id();
    std::vector<ExtruderFilterData> extruders;
    m_slots.clear();
    m_candidates.clear();

    if (config_container_id != Domain::INVALID_ID) {
        const Domain::ConfigContainer& config_container = m_project_interactor.selected_config_container();
        const std::vector<Domain::ColorRGB> colors = m_project_interactor.project_settings_interactor().get_colors(
            m_project_interactor.selected_project_id(),
            config_container_id
        );
        const Domain::Preset::SelectedPresetConfigPack config_pack(config_container.selected_preset());
        const auto& materials = config_container.selected_preset().materials;

        // Keep the toggles the user has set for extruders that are still there.
        const auto was_enabled = [this](unsigned int id)
        {
            for (size_t i = 0; i < m_extruders->size(); ++i) {
                if (m_extruders->at(i).extruder_id_1based == id) {
                    return m_extruders->at(i).enabled;
                }
            }
            return true;
        };

        // Only real printer slots, like the Color Mixing window; the project color list can be longer.
        const size_t slot_count = std::min<size_t>(
            colors.size(),
            config_container.selected_preset().hw_config.material_slot_count()
        );
        for (size_t i = 0; i < slot_count; ++i) {
            const unsigned int id = static_cast<unsigned int>(i + 1);
            std::string filament_type;
            if (i < config_pack.filament_size()) {
                const Domain::FilamentSettings& filament = config_pack.get_filament(i);
                if (const Domain::ConfigItem* item = filament.items.find("filament_type"); item != nullptr) {
                    filament_type = item->get<std::string>();
                }
            }
            m_slots.push_back({Algorithms::Color::encode_color(colors[i]), std::move(filament_type)});

            const std::string material_name = i < materials.size() ? materials[i].name : std::string{};
            extruders.push_back(
                {id,
                 ImColor(colors[i].r(), colors[i].g(), colors[i].b()),
                 was_enabled(id),
                 material_name.empty() ?
                     fmt::format(fmt::runtime(_u8L("Extruder {}")), id) :
                     fmt::format(fmt::runtime(_u8L("Extruder {}: {}")), id, material_name)}
            );
        }
        m_candidates = VirtualExtruderPresets::build_blend_candidates(m_slots);
    }

    m_extruders->reset(std::move(extruders));
    this->rebuild_blend_tiles();
    this->update_selection_info();
}

bool ColorMappingDialog::is_extruder_enabled(unsigned int extruder_id_1based) const
{
    for (size_t i = 0; i < m_extruders->size(); ++i) {
        if (m_extruders->at(i).extruder_id_1based == extruder_id_1based) {
            return m_extruders->at(i).enabled;
        }
    }
    return false;
}

std::vector<unsigned int> ColorMappingDialog::enabled_extruder_ids() const
{
    std::vector<unsigned int> ids;
    for (size_t i = 0; i < m_extruders->size(); ++i) {
        if (m_extruders->at(i).enabled) {
            ids.push_back(m_extruders->at(i).extruder_id_1based);
        }
    }
    return ids;
}

std::optional<unsigned int> ColorMappingDialog::project_blend_id(const BlendPreset& preset) const
{
    if (m_project_interactor.selected_config_container_id() == Domain::INVALID_ID) {
        return std::nullopt;
    }
    for (const Domain::VirtualExtruder& v : m_project_interactor.selected_config_container().virtual_extruders()) {
        if (VirtualExtruderPresets::is_same_blend(v, preset)) {
            return v.id;
        }
    }
    return std::nullopt;
}

bool ColorMappingDialog::is_project_blend(const BlendPreset& preset) const
{
    return this->project_blend_id(preset).has_value();
}

void ColorMappingDialog::set_all_blends(const bool in_palette)
{
    for (const size_t candidate : m_visible_candidates) {
        const BlendPreset& preset = m_candidates.at(candidate);
        if (const std::optional<unsigned int> id = this->project_blend_id(preset)) {
            if (in_palette) {
                m_excluded_project_blends.erase(*id);
            } else {
                m_excluded_project_blends.insert(*id);
            }
        } else if (in_palette && ! this->is_selected_blend(preset)) {
            m_selected_blends.push_back(preset);
        }
    }
    if (! in_palette) {
        m_selected_blends.clear();
    }
    this->rebuild_blend_tiles();
    this->reapply_if_enabled();
}

bool ColorMappingDialog::is_selected_blend(const BlendPreset& preset) const
{
    return std::any_of(
        m_selected_blends.begin(),
        m_selected_blends.end(),
        [&preset](const BlendPreset& other)
        { return other.extruder_ids_1based == preset.extruder_ids_1based && other.ratios_percent == preset.ratios_percent; }
    );
}

BlendTileData ColorMappingDialog::make_tile(const BlendPreset& preset, const size_t candidate_index) const
{
    std::string label;
    std::string recipe;
    for (size_t i = 0; i < preset.extruder_ids_1based.size(); ++i) {
        if (i > 0) {
            label += '+';
            recipe += " + ";
        }
        label += std::to_string(preset.extruder_ids_1based.at(i));
        recipe += fmt::format(
            // TRN "Ext" is short for "Extruder". 1st {} is the extruder number, 2nd {} is its share in percent
            fmt::runtime(_u8L("Ext {} ({} %)")),
            preset.extruder_ids_1based.at(i),
            preset.ratios_percent.at(i)
        );
    }

    const std::optional<unsigned int> project_id = this->project_blend_id(preset);
    const bool in_project = project_id.has_value();
    const bool in_palette = in_project ? ! m_excluded_project_blends.contains(*project_id) : this->is_selected_blend(preset);
    const bool selected   = in_palette && ! in_project;
    std::string tooltip   = recipe;
    if (in_project) {
        tooltip += "\n" + (in_palette ? _u8L("A virtual extruder of this project, in the palette - click to leave it out.") :
                                         _u8L("A virtual extruder of this project, left out - click to include it."));
    } else if (selected) {
        tooltip += "\n" + _u8L("In the palette - click to remove.");
    } else {
        tooltip += "\n" + _u8L("Click to add to the palette.");
    }

    return {
        preset,
        ColorMix::parse_hex_color(VirtualExtruderPresets::preset_color(preset, m_slots)),
        VirtualExtruderPresets::preset_perceptual_color(preset, m_slots),
        label,
        tooltip,
        candidate_index,
        in_palette
    };
}

void ColorMappingDialog::rebuild_blend_tiles()
{
    m_visible_candidates.clear();
    std::vector<BlendTileData> tiles;
    for (size_t i = 0; i < m_candidates.size() && tiles.size() < MAX_SHOWN_BLENDS; ++i) {
        const BlendPreset& preset = m_candidates[i];
        const bool all_enabled    = std::all_of(
            preset.extruder_ids_1based.begin(),
            preset.extruder_ids_1based.end(),
            [this](unsigned int id) { return this->is_extruder_enabled(id); }
        );
        if (! all_enabled) {
            continue;
        }
        tiles.push_back(this->make_tile(preset, i));
    }

    // Laid out as a palette, like the blends of the Color Mix panel, not in the order they are generated in.
    std::stable_sort(tiles.begin(), tiles.end(), ColorMix::blend_tile_palette_less);
    for (const BlendTileData& tile : tiles) {
        m_visible_candidates.push_back(tile.candidate_index);
    }

    m_blends_empty_hint->set_visible(tiles.empty());
    m_blend_tiles->reset(std::move(tiles));
}

void ColorMappingDialog::on_extruder_toggled(const size_t index)
{
    ExtruderFilterData extruder = m_extruders->at(index);
    extruder.enabled            = ! extruder.enabled;
    m_extruders->set(std::move(extruder), index);
    this->rebuild_blend_tiles();
    this->reapply_if_enabled();
}

void ColorMappingDialog::on_blend_clicked(const size_t index)
{
    if (index >= m_visible_candidates.size()) {
        return;
    }
    const BlendPreset preset = m_candidates.at(m_visible_candidates.at(index));
    if (const std::optional<unsigned int> project_id = this->project_blend_id(preset)) {
        // A blend of the project is in the palette unless it was switched off here.
        if (! m_excluded_project_blends.erase(*project_id)) {
            m_excluded_project_blends.insert(*project_id);
        }
        m_blend_tiles->set(this->make_tile(preset, m_visible_candidates.at(index)), index);
        this->reapply_if_enabled();
        return;
    }

    if (this->is_selected_blend(preset)) {
        m_selected_blends.erase(
            std::remove_if(
                m_selected_blends.begin(),
                m_selected_blends.end(),
                [&preset](const BlendPreset& other) {
                    return other.extruder_ids_1based == preset.extruder_ids_1based
                        && other.ratios_percent == preset.ratios_percent;
                }
            ),
            m_selected_blends.end()
        );
    } else {
        m_selected_blends.push_back(preset);
    }
    m_blend_tiles->set(this->make_tile(preset, m_visible_candidates.at(index)), index);
    this->reapply_if_enabled();
}

void ColorMappingDialog::update_working_volumes()
{
    const Domain::SelectionId project_id = m_project_interactor.selected_project_id();
    if (! m_project_interactor.scene_interactor().selected_volumes().empty()) {
        Domain::ElementRefs volumes = m_project_interactor.selected_volumes_with_source_file();
        if (project_id != m_working_project_id || volumes != m_working_volumes) {
            m_last_source.reset(); // another model, which has not been painted from the panel yet
        }
        m_working_volumes    = std::move(volumes);
        m_working_project_id = project_id;
    } else if (project_id != m_working_project_id) {
        // The remembered model belongs to another project.
        m_working_volumes.clear();
        m_working_project_id = project_id;
        m_last_source.reset();
    }
}

void ColorMappingDialog::update_selection_info()
{
    this->update_working_volumes();
    const size_t count = m_working_volumes.size();
    m_selection_info->set_text(
        count == 0 ?
            _u8L("Select a model that was imported from a file with colors.") :
            fmt::format(fmt::runtime(_u8L("{} model part(s) can be painted from their files.")), count)
    );
}

void ColorMappingDialog::reapply_if_enabled()
{
    this->update_selection_info();
    m_reapply_pending = m_auto_reapply->checked() && m_last_source.has_value() && ! m_working_volumes.empty();
}

void ColorMappingDialog::render_body(const Domain::Vec2f& pos, const Domain::Vec2f& size)
{
    if (m_reapply_pending) {
        m_reapply_pending = false;
        if (m_auto_reapply->checked() && m_last_source.has_value() && ! m_working_volumes.empty()) {
            this->paint_working_volumes(*m_last_source);
        }
    }
    GizmoWindow::render_body(pos, size);
}

void ColorMappingDialog::apply(const ObjColorSource source)
{
    this->update_selection_info();
    if (m_working_volumes.empty()) {
        return;
    }
    m_last_source = source;
    this->paint_working_volumes(source);
}

void ColorMappingDialog::paint_working_volumes(const ObjColorSource source)
{
    const Domain::ElementRefs& volumes = m_working_volumes;

    const std::vector<unsigned int> chosen = this->enabled_extruder_ids();

    // Chosen blends that need an extruder that is toggled off are not offered.
    std::vector<BlendPreset> blends;
    for (const BlendPreset& blend : m_selected_blends) {
        const bool all_enabled = std::all_of(
            blend.extruder_ids_1based.begin(),
            blend.extruder_ids_1based.end(),
            [this](unsigned int id) { return this->is_extruder_enabled(id); }
        );
        if (all_enabled) {
            blends.push_back(blend);
        }
    }

    m_project_interactor.apply_model_colors_from_files(
        m_project_interactor.selected_project_id(),
        m_project_interactor.selected_config_container_id(),
        volumes,
        source,
        chosen,
        blends,
        m_excluded_project_blends
    );

    // The blends that got created are virtual extruders of the project now, the others stay chosen.
    m_selected_blends.erase(
        std::remove_if(
            m_selected_blends.begin(),
            m_selected_blends.end(),
            [this](const BlendPreset& blend) { return this->is_project_blend(blend); }
        ),
        m_selected_blends.end()
    );
    this->rebuild_blend_tiles();
}

} // namespace Slic3r::App::Plater
