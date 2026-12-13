#include "Slic3r/App/ExtruderPickerDialog.hpp"

#include "Slic3r/App/Navigator.hpp"
#include "Slic3r/App/Yoga/LayoutButton.hpp"
#include "Slic3r/App/Yoga/Text.hpp"
#include "Slic3r/Biz/I18N/I18N.hpp"

#include <fmt/format.h>

namespace Slic3r::App {

ExtruderPickerDialog::ExtruderPickerDialog(
    const std::string& title,
    const std::string& text,
    std::vector<ExtruderChoice> extruders,
    IMsgBoxProvider::FnExtrudersPicked fn_picked,
    IMsgBoxProvider::FnCancelled fn_cancelled,
    Navigator& navigator
) :
    Yoga::Dialog("ExtruderPickerDialog"),
    m_navigator(navigator),
    m_fn_picked(std::move(fn_picked)),
    m_fn_cancelled(std::move(fn_cancelled)),
    m_filters(std::make_shared<Biz::ObservableList<ColorMix::ExtruderFilterData>>())
{
    using namespace Yoga;

    set_closable(true);
    content_item()->set_modal(true);

    append_tab(title);

    content()->set_orientation(Orientation::Vertical);
    content()->set_gap(10_fpx);
    if (!text.empty()) {
        Text* intro = content()->emplace_back<Text>(text);
        intro->set_wrap_mode(Text::WrapMode::Wrap);
    }

    std::vector<ColorMix::ExtruderFilterData> filters;
    filters.reserve(extruders.size());
    for (const ExtruderChoice& extruder : extruders) {
        filters.push_back(
            {extruder.extruder_id_1based,
             ImColor(extruder.color.r(), extruder.color.g(), extruder.color.b()),
             extruder.selected,
             extruder.material_name.empty() ?
                 fmt::format(
                     // TRN {} is the extruder number
                     fmt::runtime(Biz::_u8L("Extruder {}")),
                     extruder.extruder_id_1based
                 ) :
                 fmt::format(
                     // TRN The first {} is the extruder number, the second the name of its material
                     fmt::runtime(Biz::_u8L("Extruder {}: {}")),
                     extruder.extruder_id_1based,
                     extruder.material_name
                 )}
        );
    }
    m_filters->reset(std::move(filters));

    const auto toggled = [this](const size_t index)
    {
        ColorMix::ExtruderFilterData filter = m_filters->at(index);
        filter.enabled                      = !filter.enabled;
        m_filters->set(std::move(filter), index);
    };
    m_list_view = content()->emplace_back<FilterListView>(FilterListViewFactory{toggled});
    m_list_view->set_orientation(Orientation::Horizontal);
    m_list_view->set_flex_wrap(YGWrapWrap);
    m_list_view->set_gap(4_fpx);
    m_list_view->set_source_list(m_filters.get());

    Item* buttons_row = content()->emplace_back<Item>();
    buttons_row->set_orientation(Orientation::Horizontal);
    buttons_row->set_gap(10_fpx);
    buttons_row->set_padding(5_fpx);
    buttons_row->set_justify_content(YGJustifyCenter);

    const Paddings button_padding(15_fpx, 5_fpx);
    m_ok_button = buttons_row->emplace_back<LayoutButton>(Biz::_u8L("OK"));
    m_ok_button->set_content_padding(button_padding);
    m_ok_button->callbacks().action = [this]() { this->accept(); };

    LayoutButton* cancel_btn = buttons_row->emplace_back<LayoutButton>(Biz::_u8L("Cancel"));
    cancel_btn->set_content_padding(button_padding);
    cancel_btn->callbacks().action = [this]() { this->close_action(); };
}

ExtruderPickerDialog::~ExtruderPickerDialog()
{
    // The list is destroyed before the list view in the base class, which must not use it any more.
    m_list_view->set_source_list(static_cast<Biz::IObservableList<ColorMix::ExtruderFilterData>*>(nullptr));
}

void ExtruderPickerDialog::accept()
{
    std::vector<unsigned int> picked;
    for (size_t i = 0; i < m_filters->size(); ++i) {
        const ColorMix::ExtruderFilterData& filter = m_filters->at(i);
        if (filter.enabled) {
            picked.push_back(filter.extruder_id_1based);
        }
    }

    m_answered = true;
    if (m_fn_picked) {
        m_fn_picked(picked);
    }
    m_navigator.set_modal_dialog(ModalDialog::None);
}

void ExtruderPickerDialog::close_action()
{
    // Closing after an answer must not count as cancelling.
    if (!m_answered && m_fn_cancelled) {
        m_fn_cancelled();
    }
    m_answered = true;
    m_navigator.set_modal_dialog(ModalDialog::None);
}

} // namespace Slic3r::App
