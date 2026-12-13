#pragma once

#include "Slic3r/App/ColorMix/ExtruderFilterButton.hpp"
#include "Slic3r/App/IMsgBoxProvider.hpp"
#include "Slic3r/App/Yoga/Dialog.hpp"
#include "Slic3r/App/Yoga/ListView.hpp"
#include "Slic3r/Biz/ObservableList.hpp"

#include <memory>
#include <string>
#include <vector>

namespace Slic3r::App {

class Navigator;

/**
 * @brief Modal dialog to toggle which extruders to use, e.g. for painting a model with its own colors.
 */
class ExtruderPickerDialog : public Yoga::Dialog
{
public:
    ExtruderPickerDialog(
        const std::string& title,
        const std::string& text,
        std::vector<ExtruderChoice> extruders,
        IMsgBoxProvider::FnExtrudersPicked fn_picked,
        IMsgBoxProvider::FnCancelled fn_cancelled,
        Navigator& navigator
    );
    ~ExtruderPickerDialog() override;

protected:
    void close_action() override;

private:
    using FilterListViewFactory = Yoga::ViewFactory<
        ColorMix::ExtruderFilterButton,
        ColorMix::ExtruderFilterData,
        ColorMix::ExtruderFilterButton::FnIndexClicked>;
    using FilterListView =
        Yoga::ListView<ColorMix::ExtruderFilterButton, ColorMix::ExtruderFilterData, FilterListViewFactory>;

    void accept();

    Navigator& m_navigator;
    IMsgBoxProvider::FnExtrudersPicked m_fn_picked;
    IMsgBoxProvider::FnCancelled m_fn_cancelled;
    std::shared_ptr<Biz::ObservableList<ColorMix::ExtruderFilterData>> m_filters;
    FilterListView* m_list_view{nullptr};
    Yoga::LayoutButton* m_ok_button{nullptr};
    bool m_answered{false};
};

} // namespace Slic3r::App
