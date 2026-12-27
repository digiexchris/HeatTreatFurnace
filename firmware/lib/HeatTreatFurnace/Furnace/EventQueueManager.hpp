#ifndef HEATTREATFURNACE_FURNACE_EVENT_QUEUE_MANAGER_HPP
#define HEATTREATFURNACE_FURNACE_EVENT_QUEUE_MANAGER_HPP

#include "Log/LogService.hpp"

#include <etl/message.h>
#include <etl/pool.h>
#include <mutex>

#include "EventQueue.hpp"

namespace HeatTreatFurnace::Furnace
{
    /**
     * @brief Thread-safe manager for the FSM event FIFO queue
     *
     * Manages posting events and draining them for processing in FIFO order.
     * Handles overflow conditions by routing to ERROR state.
     */
    class EventQueueManager
    {
    public:
        explicit EventQueueManager(Log::LogService& aLogger);

        /**
         * @brief Post an event to the queue
         * @param aMsg The event message to post
         * @return true if posted successfully, false if queue is full
         */
        template <typename T>
        bool Post(T const& aMsg)
        {
            std::lock_guard<std::recursive_mutex> lock(myMutex);

            // The packet being handled has left the queue but still holds a pool slot
            const bool hasRoom = (!myQueue.full()) && (!myEventPool.full());

            if (hasRoom)
            {
                myQueue.push(myEventPool.create(aMsg));
            }
            else
            {
                PrivHandleOverflow(static_cast<EventId>(aMsg.get_message_id()));
            }

            return hasRoom;
        }

        /**
         * @brief Drain and process all events from the queue in FIFO order
         * @param aHandler Callback to process each message (typically FSM receive)
         */
        template <typename Handler>
        void DrainQueue(const Handler& aHandler)
        {
            MessagePacket* packet = PrivPopFront();
            while (packet != nullptr)
            {
                aHandler(packet->get());
                PrivRelease(packet);
                packet = PrivPopFront();
            }
        }

        /**
         * @brief Flush all events from the queue without processing
         *
         * Clears the queue and releases all packets back to the pool.
         * Used when an error event is posted to discard pending events.
         */
        void Flush()
        {
            std::lock_guard<std::recursive_mutex> lock(myMutex);
            MessagePacket* packet = PrivPopFront();
            while (packet != nullptr)
            {
                PrivRelease(packet);
                packet = PrivPopFront();
            }
        }

        /**
         * @brief Get the current overflow counter value
         * @return Number of events dropped due to queue overflow
         */
        [[nodiscard]] uint32_t GetOverflowCount() const noexcept;

        /**
         * @brief Reset the overflow counter to zero
         */
        void ResetOverflowCount() noexcept;

    private:
        EventQueue myQueue;
        etl::pool<MessagePacket, 48U> myEventPool; //statically allocated memory for creating events on
        std::recursive_mutex myMutex;
        uint32_t myOverflowCount{0U};
        Log::LogService& myLogger;

        /// Count and log an event dropped because the queue is full
        void PrivHandleOverflow(EventId anEvtId);

        /// Remove the oldest packet, or return nullptr if the queue is empty. The caller must release it
        [[nodiscard]] MessagePacket* PrivPopFront();

        void PrivRelease(const MessagePacket* aPacket);
    };
} // namespace HeatTreatFurnace::FSM

#endif // HEATTREATFURNACE_FURNACE_EVENT_QUEUE_MANAGER_HPP
