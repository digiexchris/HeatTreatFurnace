#include "Control/ProfileRunner.hpp"

#include "Text/Counting.hpp"

namespace HeatTreatFurnace::Control
{
    void ProfileRunner::Load(const Furnace::Profile& aProfile)
    {
        const Position startOfProfile;
        myProfile = aProfile;
        myPosition = startOfProfile;
        myIsInProgress = false;
        myIsCompleted = false;
        myCharge = 0.0;
        myProfileNumber = Text::Next(myProfileNumber);
    }

    void ProfileRunner::Clear()
    {
        const Furnace::Profile empty;
        Load(empty);
    }

    bool ProfileRunner::Restore(const Furnace::Profile& aProfile, const RunPlace& aPlace)
    {
        const std::uint16_t segment = aPlace.segment;
        const std::size_t index = segment;
        bool isValid = !aProfile.segments.empty();

        if (isValid && aPlace.isInProgress)
        {
            isValid = (index < aProfile.segments.size()) && (aPlace.elapsed.count() >= 0) &&
                      (aPlace.elapsed.count() < PrivGetLength(aProfile.segments[index]).count());
        }

        if (isValid)
        {
            Load(aProfile);
            if (aPlace.isInProgress)
            {
                myPosition.segment = index;
                myPosition.elapsed = aPlace.elapsed;
                myRampStartTemp = aPlace.rampStartTemp;
                myCharge = aPlace.charge;
                myIsInProgress = true;
                myRunNumber = Text::Next(myRunNumber);
            }
        }

        return isValid;
    }

    void ProfileRunner::Begin(const Position& aPosition, float aKilnTemp)
    {
        myCharge = 0.0;
        myRunNumber = Text::Next(myRunNumber);
        myPosition = aPosition;
        myIsInProgress = true;
        myIsCompleted = false;

        // Part way into a later segment, the ramp is already under way from the previous target
        const std::size_t segment = aPosition.segment;
        myRampStartTemp = aKilnTemp;
        if ((segment > 0U) && (aPosition.elapsed.count() > 0))
        {
            myRampStartTemp = myProfile.segments[segment - 1U].target;
        }
    }

    float ProfileRunner::Advance(Millis anElapsed)
    {
        if (myIsInProgress && (anElapsed.count() > 0))
        {
            const Furnace::ProfileSegment& segment = myProfile.segments[myPosition.segment];
            const Millis length = PrivGetLength(segment);
            myPosition.elapsed += anElapsed;

            // One segment at most per call, so the kiln has to reach each target before the next one starts
            if (myPosition.elapsed.count() >= length.count())
            {
                const std::size_t next = PrivGetNext(myPosition.segment);
                if (next < myProfile.segments.size())
                {
                    myRampStartTemp = segment.target;
                    myPosition.elapsed -= length;
                    myPosition.segment = next;
                }
                else
                {
                    myPosition.elapsed = length;
                    myIsInProgress = false;
                    myIsCompleted = true;
                }
            }
        }

        return PrivGetTarget();
    }

    bool ProfileRunner::FindSegment(std::uint16_t aNumber, Position& aPosition) const
    {
        const std::size_t number = aNumber;
        bool found = false;

        if ((number > 0U) && (number <= myProfile.segments.size()))
        {
            aPosition.segment = number - 1U;
            aPosition.elapsed = Millis{0};
            found = true;
        }

        return found;
    }

    bool ProfileRunner::FindMinute(std::uint16_t aMinute, Position& aPosition) const
    {
        Millis remaining = std::chrono::minutes(aMinute);
        std::size_t index = 0U;
        bool found = false;

        while ((!found) && (index < myProfile.segments.size()))
        {
            const Millis length = PrivGetLength(myProfile.segments[index]);
            if (remaining.count() < length.count())
            {
                aPosition.segment = index;
                aPosition.elapsed = remaining;
                found = true;
            }
            else
            {
                remaining -= length;
                index = PrivGetNext(index);
            }
        }

        return found;
    }

    bool ProfileRunner::IsLoaded() const
    {
        return !myProfile.segments.empty();
    }

    bool ProfileRunner::IsInProgress() const
    {
        return myIsInProgress;
    }

    bool ProfileRunner::IsCompleted() const
    {
        return myIsCompleted;
    }

    ProfileRunner::Progress ProfileRunner::GetProgress() const
    {
        Progress progress;
        progress.name = myProfile.name;
        progress.segmentCount = static_cast<std::uint16_t>(myProfile.segments.size());

        if (myIsInProgress)
        {
            progress.segment = static_cast<std::uint16_t>(PrivGetNext(myPosition.segment));
            progress.segmentElapsed = myPosition.elapsed;
            progress.profileElapsed = myPosition.elapsed;
        }

        std::size_t index = 0U;
        for (const Furnace::ProfileSegment& segment : myProfile.segments)
        {
            const Millis length = PrivGetLength(segment);
            progress.profileLength += length;
            if (myIsInProgress && (index < myPosition.segment))
            {
                progress.profileElapsed += length;
            }
            index = PrivGetNext(index);
        }

        return progress;
    }

    RunPlace ProfileRunner::GetPlace() const
    {
        RunPlace place;
        place.charge = myCharge;
        place.isInProgress = myIsInProgress;
        place.segment = static_cast<std::uint16_t>(myPosition.segment);
        place.elapsed = myPosition.elapsed;
        place.rampStartTemp = myRampStartTemp;
        return place;
    }

    const Furnace::Profile& ProfileRunner::GetProfile() const&
    {
        return myProfile;
    }

    void ProfileRunner::AddCharge(double anAmount)
    {
        myCharge += anAmount;
    }

    std::uint32_t ProfileRunner::GetProfileNumber() const
    {
        return myProfileNumber;
    }

    std::uint32_t ProfileRunner::GetRunNumber() const
    {
        return myRunNumber;
    }

    float ProfileRunner::PrivGetTarget() const
    {
        const Furnace::ProfileSegment& segment = myProfile.segments[myPosition.segment];
        const Millis rampTime = segment.rampTime;
        float target = segment.target;

        if (myPosition.elapsed.count() < rampTime.count())
        {
            const float fraction = static_cast<float>(myPosition.elapsed.count()) / static_cast<float>(rampTime.count());
            target = myRampStartTemp + ((segment.target - myRampStartTemp) * fraction);
        }

        return target;
    }

    std::size_t ProfileRunner::PrivGetNext(std::size_t anIndex)
    {
        return (anIndex < Furnace::MAX_PROFILE_SEGMENTS) ? (anIndex + 1U) : anIndex;
    }

    Millis ProfileRunner::PrivGetLength(const Furnace::ProfileSegment& aSegment)
    {
        return Millis{aSegment.rampTime} + Millis{aSegment.dwellTime};
    }
}
