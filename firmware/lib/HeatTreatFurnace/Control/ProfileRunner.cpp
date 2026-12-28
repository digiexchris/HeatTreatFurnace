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
        myIsMoved = false;
        myStoppedAt.reset();
        PrivResetRun();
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

        if (isValid)
        {
            isValid = (index < aProfile.segments.size()) && (aPlace.elapsed.count() >= 0) &&
                      (aPlace.elapsed.count() < PrivGetLength(aProfile.segments[index]).count());
        }

        if (isValid)
        {
            Load(aProfile);
            myPosition.segment = index;
            myPosition.elapsed = aPlace.elapsed;
            if (aPlace.isInProgress)
            {
                myIsMoved = aPlace.isMoved;
                myIsEnded = aPlace.isEnded;
                myCharge = aPlace.charge;
                myRunTime = aPlace.runTime;
                myWaitTime = aPlace.waitTime;
                myIsInProgress = true;
                myRunNumber = Text::Next(myRunNumber);
            }
        }

        return isValid;
    }

    void ProfileRunner::Begin()
    {
        Rewind();
        const bool isRestart = myIsMoved && PrivIsNearBeginning();
        if ((!myIsInProgress) || myIsEnded || isRestart)
        {
            PrivResetRun();
            myRunNumber = Text::Next(myRunNumber);
            myIsInProgress = true;
        }
        myRunTime += myStoppedTime;
        myStoppedTime = Millis{0};
        myIsMoved = false;
        myStoppedAt.reset();
    }

    void ProfileRunner::Jump(const Position& aPosition, bool anIsHeating)
    {
        const Position previous = myPosition;
        myPosition = aPosition;
        if (myIsInProgress && (!anIsHeating))
        {
            if (!myIsMoved)
            {
                myStoppedAt = previous;
            }
            myIsMoved = true;
            if (myStoppedAt.has_value())
            {
                // Places are chosen in whole seconds, so that's how closely it can be moved back
                const auto stoppedSecond = std::chrono::duration_cast<std::chrono::seconds>(myStoppedAt->elapsed);
                const auto chosenSecond = std::chrono::duration_cast<std::chrono::seconds>(aPosition.elapsed);
                if ((myStoppedAt->segment == aPosition.segment) && (stoppedSecond.count() == chosenSecond.count()))
                {
                    myPosition = *myStoppedAt;
                    myIsMoved = false;
                }
            }
        }
        myIsCompleted = false;
        myJumpNumber = Text::Next(myJumpNumber);
    }

    void ProfileRunner::Rewind()
    {
        if (myIsCompleted)
        {
            const Position startOfProfile;
            myPosition = startOfProfile;
            myIsCompleted = false;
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

        return GetTarget();
    }

    bool ProfileRunner::FindTime(Millis aTime, Position& aPosition) const
    {
        Millis remaining = aTime;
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
        }
        if (IsLoaded())
        {
            progress.placeSegment = static_cast<std::uint16_t>(PrivGetNext(myPosition.segment));
            progress.segmentElapsed = myPosition.elapsed;
            progress.profileElapsed = PrivGetTime(myPosition);
        }
        if (myIsInProgress && ((!myIsMoved) || myStoppedAt.has_value()))
        {
            progress.stoppedAt = PrivGetTime(myIsMoved ? *myStoppedAt : myPosition);
        }

        progress.profileLength = PrivGetProfileLength();
        return progress;
    }

    RunPlace ProfileRunner::GetPlace() const
    {
        RunPlace place;
        place.charge = myCharge;
        place.runTime = myRunTime;
        place.waitTime = myWaitTime;
        place.stoppedTime = myStoppedTime;
        place.isEnded = myIsEnded;
        place.isInProgress = myIsInProgress;
        place.isMoved = myIsMoved;
        if (!myIsCompleted)
        {
            // A completed run starts again from the beginning
            place.segment = static_cast<std::uint16_t>(myPosition.segment);
            place.elapsed = myPosition.elapsed;
        }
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

    void ProfileRunner::ScaleCharge(double aFactor)
    {
        myCharge *= aFactor;
    }

    void ProfileRunner::AddRunTime(Millis anElapsed, bool anIsWaiting)
    {
        if (myIsInProgress)
        {
            myRunTime += anElapsed;
            if (anIsWaiting)
            {
                myWaitTime += anElapsed;
            }
        }
    }

    void ProfileRunner::AddStoppedTime(Millis anElapsed)
    {
        constexpr Millis LONGEST_STOP = std::chrono::hours(1);
        if (myIsInProgress && (!myIsEnded))
        {
            myStoppedTime += anElapsed;
            myIsEnded = myStoppedTime.count() >= LONGEST_STOP.count();
        }
    }

    std::uint32_t ProfileRunner::GetProfileNumber() const
    {
        return myProfileNumber;
    }

    std::uint32_t ProfileRunner::GetRunNumber() const
    {
        return myRunNumber;
    }

    std::uint32_t ProfileRunner::GetJumpNumber() const
    {
        return myJumpNumber;
    }

    Millis ProfileRunner::PrivGetTime(const Position& aPosition) const
    {
        Millis time = aPosition.elapsed;
        std::size_t index = 0U;
        while (index < aPosition.segment)
        {
            time += PrivGetLength(myProfile.segments[index]);
            index = PrivGetNext(index);
        }
        return time;
    }

    Millis ProfileRunner::PrivGetProfileLength() const
    {
        Millis length{0};
        for (const Furnace::ProfileSegment& segment : myProfile.segments)
        {
            length += PrivGetLength(segment);
        }
        return length;
    }

    bool ProfileRunner::PrivIsNearBeginning() const
    {
        const Millis beginning = PrivGetProfileLength() / 5; // 20%
        return PrivGetTime(myPosition).count() <= beginning.count();
    }

    void ProfileRunner::PrivResetRun()
    {
        myCharge = 0.0;
        myRunTime = Millis{0};
        myWaitTime = Millis{0};
        myStoppedTime = Millis{0};
        myIsEnded = false;
    }

    float ProfileRunner::GetTarget() const
    {
        return GetTargetAt(myPosition);
    }

    float ProfileRunner::GetTargetAt(const Position& aPosition) const
    {
        const Furnace::ProfileSegment& segment = myProfile.segments[aPosition.segment];
        const Millis rampTime = segment.rampTime;
        float target = segment.target;

        if (aPosition.elapsed.count() < rampTime.count())
        {
            // Known from the profile alone, so the planned line is the same wherever the run starts
            const std::size_t index = aPosition.segment;
            const float rampStart = (index > 0U) ? myProfile.segments[index - 1U].target : myProfile.startTemp;
            const float fraction = static_cast<float>(aPosition.elapsed.count()) / static_cast<float>(rampTime.count());
            target = rampStart + ((segment.target - rampStart) * fraction);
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
