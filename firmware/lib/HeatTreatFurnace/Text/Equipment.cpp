#include "Text/Equipment.hpp"

namespace HeatTreatFurnace::Text
{
    namespace
    {
        /// Without the first letter, which keeps the message's capital or small letter
        struct Name
        {
            char capital;
            char small;
            const char* rest;
        };

        [[nodiscard]] Name GetName(Equipment anEquipment)
        {
            Name name{'F', 'f', "urnace"};
            if (anEquipment == Equipment::Kiln)
            {
                name = Name{'K', 'k', "iln"};
            }
            if (anEquipment == Equipment::Oven)
            {
                name = Name{'O', 'o', "ven"};
            }
            return name;
        }
    }

    void AppendFor(etl::istring& aText, const etl::string_view& aMessage, Equipment anEquipment)
    {
        const etl::string_view word("urnace");
        const Name name = GetName(anEquipment);
        etl::string_view rest = aMessage;
        std::size_t found = rest.find(word);

        while ((found > 0U) && (found < rest.size()))
        {
            const char first = rest.at(found - 1U);
            const etl::string_view before = rest.substr(0U, found - 1U);
            (void)aText.append(before.begin(), before.end());
            aText.push_back((first == 'F') ? name.capital : name.small);
            (void)aText.append(name.rest);
            rest.remove_prefix(found);
            rest.remove_prefix(word.size());
            found = rest.find(word);
        }
        (void)aText.append(rest.begin(), rest.end());
    }
}
