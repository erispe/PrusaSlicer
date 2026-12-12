#pragma once

#include "Slic3r/Biz/Platform/WithListeners.hpp"
#include "Slic3r/Biz/Preset/IPrinterPresetSelectorListener.hpp"
#include "Slic3r/Biz/Preset/PreferredMaterialTypes.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json_fwd.hpp>

namespace Slic3r::Domain::Preset {
struct HwPrinterConfig;
} // namespace Slic3r::Domain::Preset

namespace Slic3r::Biz::Preset {

class PresetInteractor;

/**
 * @brief Key under which Connect reports a material slot in the "tools" of a printer.
 *
 * It is the address of the slot, e.g. "3" for the fourth tool or "0.2" for the third slot of
 * a feeder (MMU) on the first tool.
 */
std::string connect_tool_key(const Domain::Preset::HwPrinterConfig& hw_config, size_t slot_index);

/**
 * @brief Filament Connect reports in a material slot.
 */
struct ConnectMaterial
{
    /// Material type, the abbreviation when Connect reports no type. Empty when the slot is not
    /// reported, is empty or has neither.
    std::string type;
    /// Uuid of the material in the material database (MDB), empty when Connect reports none.
    std::string matdb_uuid;
    /// The material with matdb_uuid from MDB, empty when MDB does not know it. Filled by the
    /// caller of PrinterPresetSelector::connect_materials(), which only reads the printer.
    std::optional<Domain::MatDb::Material> matdb_material;
    /// Color as "#rrggbb", empty when Connect reports none or a malformed one.
    std::string color;
};

class PrinterPresetSelector : public WithListeners<IPrinterPresetSelectorListener>
{
public:
    explicit PrinterPresetSelector(PresetInteractor& preset_interactor);

    /**
     * @brief Returns the filaments loaded in the Connect printer, one item per material slot of
     *        @p hw_config.
     */
    static std::vector<ConnectMaterial> connect_materials(
        const nlohmann::json& printer_json,
        const Domain::Preset::HwPrinterConfig& hw_config
    );

    /// Returns the materials preferred by the printer switch, one item per material slot.
    static PreferredMaterialTypes material_types(const std::vector<ConnectMaterial>& materials);

    /// Warns about material slots whose selected material preset doesn't have the type from
    /// @p material_types.
    void warn_material_mismatches(const PreferredMaterialTypes& material_types);

    void warn(const std::string& msg);

private:
    void warn_mismatches(const std::vector<std::string>& mismatches);

private:
    PresetInteractor& m_preset_interactor;
};

} // namespace Slic3r::Biz::Preset
