#include "Control/Mailbox.hpp"

namespace HeatTreatFurnace::Control
{
    bool Mailbox::Submit(const Command& aCommand)
    {
        std::lock_guard<std::mutex> lock(myMutex);
        const bool isAccepted = (aCommand.id != CommandId::Load) ? PrivReserve() : false;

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
            Command command;
            command.id = CommandId::Load;
            command.ticket = aTicket;
            myCommands.push(command);
            myWaitingProfile = aProfile;
            myHasWaitingProfile = true;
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
