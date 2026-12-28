#include "Control/Mailbox.hpp"

namespace HeatTreatFurnace::Control
{
    bool Mailbox::Submit(const Command& aCommand)
    {
        std::lock_guard<std::mutex> lock(myMutex);
        const bool isAccepted = ((aCommand.id != CommandId::Load) && (aCommand.id != CommandId::Configure)) ? PrivReserve() : false;

        if (isAccepted)
        {
            myCommands.push(aCommand);
        }

        return isAccepted;
    }

    bool Mailbox::SubmitLoad(std::uint32_t aTicket, const Furnace::Profile& aProfile)
    {
        std::lock_guard<std::mutex> lock(myMutex);
        const bool isAccepted = myHasWaitingProfile ? false : PrivReserve();

        if (isAccepted)
        {
            PrivPush(CommandId::Load, aTicket);
            myWaitingProfile = aProfile;
            myHasWaitingProfile = true;
        }

        return isAccepted;
    }

    bool Mailbox::SubmitSettings(std::uint32_t aTicket, const ControlSettings& someSettings, const std::optional<Measurements>& someMeasurements)
    {
        std::lock_guard<std::mutex> lock(myMutex);
        const bool isAccepted = myHasWaitingSettings ? false : PrivReserve();

        if (isAccepted)
        {
            PrivPush(CommandId::Configure, aTicket);
            myWaitingSettings = someSettings;
            myWaitingMeasurements = someMeasurements;
            myHasWaitingSettings = true;
        }

        return isAccepted;
    }

    bool Mailbox::TakeReply(Reply& aReply)
    {
        std::lock_guard<std::mutex> lock(myMutex);
        const bool hasReply = !myReplies.empty();

        if (hasReply)
        {
            aReply = myReplies.front();
            myReplies.pop();

            const std::size_t count = myReservedCount;
            if (count > 0U)
            {
                myReservedCount = count - 1U;
            }
        }

        return hasReply;
    }

    Snapshot Mailbox::GetSnapshot() const
    {
        std::lock_guard<std::mutex> lock(myMutex);
        return mySnapshot;
    }

    void Mailbox::GetProfile(Furnace::Profile& aProfile) const
    {
        std::lock_guard<std::mutex> lock(myMutex);
        aProfile = myLoadedProfile;
    }

    ControlSettings Mailbox::TakeSettings()
    {
        std::lock_guard<std::mutex> lock(myMutex);
        myHasWaitingSettings = false;
        return myWaitingSettings;
    }

    std::optional<Measurements> Mailbox::TakeMeasurements()
    {
        std::lock_guard<std::mutex> lock(myMutex);
        return myWaitingMeasurements;
    }

    void Mailbox::PublishProfile(const Furnace::Profile& aProfile)
    {
        std::lock_guard<std::mutex> lock(myMutex);
        myLoadedProfile = aProfile;
    }

    bool Mailbox::TakeCommand(Command& aCommand, Furnace::Profile& aProfile)
    {
        std::lock_guard<std::mutex> lock(myMutex);
        const bool hasCommand = !myCommands.empty();

        if (hasCommand)
        {
            aCommand = myCommands.front();
            myCommands.pop();

            if (aCommand.id == CommandId::Load)
            {
                aProfile = myWaitingProfile;
                myHasWaitingProfile = false;
            }
        }

        return hasCommand;
    }

    void Mailbox::PostReply(const Reply& aReply)
    {
        std::lock_guard<std::mutex> lock(myMutex);

        if (!myReplies.full())
        {
            myReplies.push(aReply);
        }
    }

    void Mailbox::Publish(const Snapshot& aSnapshot)
    {
        std::lock_guard<std::mutex> lock(myMutex);
        mySnapshot = aSnapshot;
    }

    void Mailbox::PrivPush(CommandId anId, std::uint32_t aTicket)
    {
        Command command;
        command.id = anId;
        command.ticket = aTicket;
        myCommands.push(command);
    }

    bool Mailbox::PrivReserve()
    {
        const std::size_t count = myReservedCount;
        bool hasRoom = false;

        if (count < MAX_COMMANDS)
        {
            myReservedCount = count + 1U;
            hasRoom = true;
        }

        return hasRoom;
    }
}
