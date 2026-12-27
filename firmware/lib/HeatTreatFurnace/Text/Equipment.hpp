#ifndef HEATTREATFURNACE_TEXT_EQUIPMENT_HPP
#define HEATTREATFURNACE_TEXT_EQUIPMENT_HPP

#include <etl/string.h>
#include <etl/string_view.h>

#include <cstdint>

namespace HeatTreatFurnace::Text
{
    /// What the user calls it. The values are those of the Equipment_Type preference
    enum class Equipment : std::uint8_t
    {
        Furnace = 0U,
        Kiln = 1U,
        Oven = 2U
    };

    /// Add a message, with "furnace" replaced by the equipment's name. Messages are written for a furnace, without "a" before it
    void AppendFor(etl::istring& aText, const etl::string_view& aMessage, Equipment anEquipment);
}

#endif // HEATTREATFURNACE_TEXT_EQUIPMENT_HPP
