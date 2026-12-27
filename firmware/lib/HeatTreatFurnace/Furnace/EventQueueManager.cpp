#include "Furnace/EventQueueManager.hpp"
#include "Log/LogService.hpp"


namespace HeatTreatFurnace::Furnace
{
    namespace
    {
        constexpr uint32_t MAX_OVERFLOW_COUNT = 0xFFFFFFFFU;
    }

    EventQueueManager::EventQueueManager(Log::LogService& aLogger)
        : myQueue(),
          myMutex(),
          myOverflowCount(0U),
          myLogger(aLogger)
    {
    }

    uint32_t EventQueueManager::GetOverflowCount() const noexcept
    {
        return myOverflowCount;
    }

    void EventQueueManager::ResetOverflowCount() noexcept
    {
        myOverflowCount = 0U;
    }

    void EventQueueManager::PrivHandleOverflow(EventId anEvtId)
    {
        const uint32_t count = myOverflowCount;
        if (count < MAX_OVERFLOW_COUNT)
        {
            myOverflowCount = count + 1U;
        }
        myLogger.Log(Log::LogLevel::Warn, "QUEUE", "Queue full inserting {}", EventIdToString(anEvtId));
    }

    MessagePacket* EventQueueManager::PrivPopFront()
    {
        std::lock_guard<std::recursive_mutex> lock(myMutex);
        MessagePacket* packet = nullptr;

        if (!myQueue.empty())
        {
            packet = myQueue.front();
            myQueue.pop();
        }

        return packet;
    }

    void EventQueueManager::PrivRelease(const MessagePacket* aPacket)
    {
        std::lock_guard<std::recursive_mutex> lock(myMutex);
        myEventPool.destroy(aPacket);
    }
} // namespace FSM

