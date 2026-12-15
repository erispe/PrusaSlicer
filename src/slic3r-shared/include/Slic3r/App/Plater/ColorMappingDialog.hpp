#pragma once

#include "Slic3r/App/ColorMix/BlendRecipeTile.hpp"
#include "Slic3r/App/ColorMix/ExtruderFilterButton.hpp"
#include "Slic3r/App/Plater/GizmoWindow.hpp"
#include "Slic3r/App/Yoga/ListView.hpp"
#include "Slic3r/Biz/Algorithms/VirtualExtruderPresets.hpp"
#include "Slic3r/Biz/Format/OBJ.hpp"
#include "Slic3r/Biz/ObservableList.hpp"
#include "Slic3r/Domain/ElementRef.hpp"
#include "Slic3r/Domain/SelectionId.hpp"

#include <optional>
#include <set>
#include <memory>
#include <vector>

namespace Slic3r::Biz {
class ProjectInteractor;
} // namespace Slic3r::Biz

namespace Slic3r::App::Yoga {
class ToggleButton;
} // namespace Slic3r::App::Yoga

namespace Slic3r::App::Plater {

/**
 * @brief Panel to paint a model from the colors in its source file, with the extruders the user picks.
 *
 * The first row toggles the physical extruders, below are the blends that can be made of the toggled
 * ones. Blends that are not virtual extruders of the project yet can be added to the palette, they
 * are only created in the project if something gets painted with them.
 *
 * The model the panel works on is remembered: it is the selection while there is one, and the last
 * selected model when the selection is cleared. Optionally the last "Apply" is repeated on it
 * whenever the toggled extruders or the palette of blends change.
 */
class ColorMappingDialog : public GizmoWindow
{
public:
    explicit ColorMappingDialog(Biz::ProjectInteractor& project_interactor);
    ~ColorMappingDialog() override;

    /// Reads the extruders of the selected printer again, e.g. after the colors changed.
    void refresh();

    void render_body(const Domain::Vec2f& pos, const Domain::Vec2f& size) override;

private:
    using BlendPreset = Biz::Algorithms::VirtualExtruderPresets::BlendPreset;
    using ExtruderListViewFactory = Yoga::ViewFactory<
        App::ColorMix::ExtruderFilterButton,
        App::ColorMix::ExtruderFilterData,
        App::ColorMix::ExtruderFilterButton::FnIndexClicked>;
    using ExtruderListView = Yoga::ListView<
        App::ColorMix::ExtruderFilterButton,
        App::ColorMix::ExtruderFilterData,
        ExtruderListViewFactory>;
    using BlendListViewFactory = Yoga::ViewFactory<
        App::ColorMix::BlendRecipeTile,
        App::ColorMix::BlendTileData,
        App::ColorMix::BlendRecipeTile::FnIndexClicked>;
    using BlendListView = Yoga::ListView<
        App::ColorMix::BlendRecipeTile,
        App::ColorMix::BlendTileData,
        BlendListViewFactory>;

    void on_extruder_toggled(size_t index);
    void on_blend_clicked(size_t index);
    void rebuild_blend_tiles();
    void update_selection_info();
    void apply(Biz::ObjColorSource source);
    /// Paints the remembered model parts from their file, see apply().
    void paint_working_volumes(Biz::ObjColorSource source);
    /// Remembers the selected model parts as the ones to paint. An empty selection keeps the
    /// remembered ones. A different model starts over, there is no "last Apply" for it yet.
    void update_working_volumes();
    /// Asks for the last Apply to be repeated on the remembered model, if the user wants that.
    /// It is done at the start of the next frame: painting changes the colors of the project, which
    /// makes the panel read its extruders again, and the button that was clicked must not go away
    /// while its callback is running.
    void reapply_if_enabled();

    bool is_extruder_enabled(unsigned int extruder_id_1based) const;
    std::vector<unsigned int> enabled_extruder_ids() const;
    /// Whether the project has a virtual extruder with exactly the blend.
    bool is_project_blend(const BlendPreset& preset) const;
    std::optional<unsigned int> project_blend_id(const BlendPreset& preset) const;
    /// Puts every shown blend in or out of the palette.
    void set_all_blends(bool in_palette);
    bool is_selected_blend(const BlendPreset& preset) const;
    App::ColorMix::BlendTileData make_tile(const BlendPreset& preset, size_t candidate_index) const;

    Biz::ProjectInteractor& m_project_interactor;

    std::shared_ptr<Biz::ObservableList<App::ColorMix::ExtruderFilterData>> m_extruders;
    std::shared_ptr<Biz::ObservableList<App::ColorMix::BlendTileData>> m_blend_tiles;
    ExtruderListView* m_extruder_list_view{nullptr};
    BlendListView* m_blend_list_view{nullptr};
    Yoga::Text* m_selection_info{nullptr};
    Yoga::Text* m_blends_empty_hint{nullptr};
    Yoga::ToggleButton* m_auto_reapply{nullptr};

    Domain::ElementRefs m_working_volumes;                   ///< Model parts the panel paints.
    Domain::SelectionId m_working_project_id{Domain::INVALID_ID};
    bool m_reapply_pending{false};
    std::optional<Biz::ObjColorSource> m_last_source;        ///< What the last Apply on them used.

    Biz::Algorithms::VirtualExtruderPresets::PhysicalExtruderSlots m_slots;
    std::vector<BlendPreset> m_candidates;      ///< All blends of the physical extruders.
    std::vector<size_t> m_visible_candidates;   ///< Indices into m_candidates shown as tiles.
    std::vector<BlendPreset> m_selected_blends; ///< New blends chosen to be in the palette.
    std::set<unsigned int> m_excluded_project_blends; ///< Virtual extruders of the project left out of the palette.
};

} // namespace Slic3r::App::Plater
