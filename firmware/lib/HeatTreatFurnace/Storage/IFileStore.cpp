#include "Storage/IFileStore.hpp"

namespace HeatTreatFurnace::Storage
{
    bool ReadAll(IFileStore& aStore, Folder aFolder, const etl::string_view& aName, etl::istring& aText)
    {
        const std::optional<std::uint32_t> size = aStore.GetSize(aFolder, aName);
        bool isRead = false;

        if (size.has_value() && (*size <= aText.capacity()))
        {
            isRead = aStore.Read(aFolder, aName, 0U, aText);
        }

        return isRead;
    }
}
