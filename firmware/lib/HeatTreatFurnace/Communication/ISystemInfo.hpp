#ifndef HEATTREATFURNACE_COMMUNICATION_ISYSTEM_INFO_HPP
#define HEATTREATFURNACE_COMMUNICATION_ISYSTEM_INFO_HPP

#include <etl/string.h>

namespace HeatTreatFurnace::Communication
{
    /// Details of the hardware for the Debug page
    class ISystemInfo
    {
    public:
        virtual ~ISystemInfo() = default;
        ISystemInfo(const ISystemInfo&) = delete;
        ISystemInfo& operator=(const ISystemInfo&) = delete;
        ISystemInfo(ISystemInfo&&) = delete;
        ISystemInfo& operator=(ISystemInfo&&) = delete;

        /// Write a JSON object. API.md lists the names that the page shows
        virtual void WriteJson(etl::istring& aJson) = 0;

        /// The running firmware's. Must stay valid
        [[nodiscard]] virtual const char* GetVersion() const = 0;

    protected:
        ISystemInfo() = default;
    };
} // namespace HeatTreatFurnace::Communication

#endif // HEATTREATFURNACE_COMMUNICATION_ISYSTEM_INFO_HPP
