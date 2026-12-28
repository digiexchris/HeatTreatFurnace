#include "Storage/ElementStore.hpp"

#include "Text/Counting.hpp"
#include "Text/Fields.hpp"

#include <etl/algorithm.h>
#include <etl/to_string.h>

#include <cmath>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        constexpr const char* FILE_NAME = "elements";

        using FieldName = etl::string<16>;

        [[nodiscard]] FieldName MakeName(const char* aStart, std::size_t anIndex)
        {
            FieldName name(aStart);
            (void)etl::to_string(static_cast<std::uint32_t>(anIndex), name, true);
            return name;
        }
    }

    ElementStore::ElementStore(IFileStore& aStore, Log::LogService& aLogger)
        : myStore(aStore),
          myLogger(aLogger)
    {
    }

    Control::ElementBands ElementStore::Load()
    {
        Control::ElementBands bands{};
        if (ReadAll(myStore, Folder::State, FILE_NAME, myText))
        {
            Drifts drifts;
            std::int32_t dismissed = 0;
            if (PrivRead(etl::string_view(myText), bands, drifts, dismissed))
            {
                myDrifts = drifts;
                myDismissed = dismissed;
                mySaved.bands = bands;
            }
            else
            {
                bands = Control::ElementBands{};
                myLogger.Log(Log::LogLevel::Warn, "Storage", "The saved element current is damaged, so it will be learned again");
            }
        }
        return bands;
    }

    etl::string_view ElementStore::Write()
    {
        PrivWrite();
        return etl::string_view(myText);
    }

    bool ElementStore::Read(const etl::string_view& aText, Control::ElementBands& someBands)
    {
        Drifts drifts;
        std::int32_t dismissed = 0;
        const bool isRead = PrivRead(aText, someBands, drifts, dismissed);
        const bool isPossible = etl::all_of(someBands.begin(), someBands.end(), [](const Control::ElementBand& aBand)
        {
            return std::isfinite(aBand.current) && std::isfinite(aBand.reference) && (aBand.current >= 0.0F) && (aBand.reference >= 0.0F);
        });
        return isRead && isPossible;
    }

    bool ElementStore::PrivRead(const etl::string_view& aText, Control::ElementBands& someBands, Drifts& someDrifts, std::int32_t& aDismissed)
    {
        Text::FieldReader reader(aText);
        std::int64_t dismissed = 0;
        std::uint32_t driftCount = 0U;
        reader.Read("dismissed_percent", dismissed);
        reader.ReadWhole("run_count", driftCount);
        while ((someDrifts.size() < driftCount) && (!someDrifts.full()))
        {
            float drift = 0.0F;
            reader.Read(MakeName("run_", someDrifts.size()).c_str(), drift);
            someDrifts.push_back(drift);
        }
        std::size_t index = 0U;
        for (Control::ElementBand& band : someBands)
        {
            reader.Read(MakeName("current_", index).c_str(), band.current);
            reader.Read(MakeName("reference_", index).c_str(), band.reference);
            index = Text::Next(index);
        }

        constexpr std::int64_t MAX_PERCENT = 1000;
        const bool isWhole = Text::IsSealed(aText);
        const bool isDismissedValid = (dismissed >= -MAX_PERCENT) && (dismissed <= MAX_PERCENT);
        const bool isValid = isWhole && reader.IsValid() && isDismissedValid;
        aDismissed = isValid ? static_cast<std::int32_t>(dismissed) : 0;
        return isValid;
    }

    void ElementStore::Update(const Control::ElementReport& aReport)
    {
        if (aReport.restartNumber != mySaved.restartNumber)
        {
            myDrifts.clear();
            myDismissed = 0;
        }
        if (aReport.runNumber != mySaved.runNumber)
        {
            if (myDrifts.full())
            {
                (void)myDrifts.erase(myDrifts.begin());
            }
            myDrifts.push_back(aReport.runDrift);
        }
        if (aReport.changeNumber != mySaved.changeNumber)
        {
            myIsSaveDue = true;
        }
        mySaved = aReport;

        if (myIsSaveDue)
        {
            PrivSave();
        }
    }

    std::int32_t ElementStore::GetNotice() const
    {
        const std::int32_t drift = PrivGetDrift();
        const bool isHigherDismissed = (drift > 0) && (drift <= myDismissed);
        const bool isLowerDismissed = (drift < 0) && (drift >= myDismissed);
        return (isHigherDismissed || isLowerDismissed) ? 0 : drift;
    }

    void ElementStore::Dismiss()
    {
        myDismissed = PrivGetDrift();
        PrivSave();
    }

    std::int32_t ElementStore::PrivGetDrift() const
    {
        constexpr float STEP = 0.1F;
        constexpr float STEP_PERCENT = 10.0F;
        constexpr float ROUNDING = 0.0001F;
        std::int32_t drift = 0;
        if (myDrifts.full())
        {
            const float lowest = *etl::min_element(myDrifts.begin(), myDrifts.end());
            const float highest = *etl::max_element(myDrifts.begin(), myDrifts.end());
            if (lowest > 0.0F)
            {
                drift = static_cast<std::int32_t>(std::floor((lowest + ROUNDING) / STEP) * STEP_PERCENT);
            }
            else if (highest < 0.0F)
            {
                drift = static_cast<std::int32_t>(std::ceil((highest - ROUNDING) / STEP) * STEP_PERCENT);
            }
            else
            {
                // They don't agree on the direction
            }
        }
        return drift;
    }

    void ElementStore::PrivWrite()
    {
        myText.clear();
        Text::AddField(myText, "dismissed_percent", static_cast<std::int64_t>(myDismissed));
        Text::AddField(myText, "run_count", static_cast<std::int64_t>(myDrifts.size()));
        std::size_t index = 0U;
        for (const float drift : myDrifts)
        {
            Text::AddField(myText, MakeName("run_", index).c_str(), drift);
            index = Text::Next(index);
        }
        index = 0U;
        for (const Control::ElementBand& band : mySaved.bands)
        {
            Text::AddField(myText, MakeName("current_", index).c_str(), band.current);
            Text::AddField(myText, MakeName("reference_", index).c_str(), band.reference);
            index = Text::Next(index);
        }
        Text::Seal(myText);
    }

    void ElementStore::PrivSave()
    {
        PrivWrite();
        const bool isSaved = myStore.Write(Folder::State, FILE_NAME, etl::string_view(myText));
        if ((!isSaved) && (!myHasSaveFailed))
        {
            myLogger.Log(Log::LogLevel::Error, "Storage", "Can't save the element current; still trying");
        }
        myHasSaveFailed = !isSaved;
        myIsSaveDue = !isSaved;
    }
}
