#ifndef HEATTREATFURNACE_COMMUNICATION_MESSAGE_CODEC_HPP
#define HEATTREATFURNACE_COMMUNICATION_MESSAGE_CODEC_HPP

#include "Communication/Generated/furnace_generated.h"
#include "Communication/IStateProvider.hpp"
#include "Storage/FurnaceClock.hpp"
#include "Storage/HistoryStore.hpp"
#include "Storage/LogStore.hpp"
#include "Storage/ProfileStore.hpp"
#include <etl/vector.h>
#include <cstdint>

namespace HeatTreatFurnace::Communication
{
    /// Longest part of a log to send in one message
    inline constexpr size_t MAX_LOG_PART = 10240;
    using LogPart = etl::string<MAX_LOG_PART>;

    /**
     * @brief Maximum size for encoded FlatBuffer messages. Fits the largest profile or a full profile list
     */
    inline constexpr size_t MAX_MESSAGE_SIZE = 12288;

    /**
     * @brief Result of decoding a client message
     */
    struct DecodedClientMessage
    {
        bool isValid = false;
        uint32_t requestId = 0;
        ::Furnace::ClientMessage messageType = ::Furnace::ClientMessage::NONE;
        const ::Furnace::ClientEnvelope* envelope = nullptr;
    };

    /**
     * @brief FlatBuffers message encoding/decoding utilities
     */
    class MessageCodec
    {
    public:
        /**
         * @brief Decode a client envelope from binary data
         * @param aData Pointer to binary data
         * @param aLen Length of data
         * @return DecodedClientMessage with envelope pointer if valid
         */
        static DecodedClientMessage DecodeClientEnvelope(const uint8_t* aData, size_t aLen);

        /**
         * @brief Encode an Ack response
         * @param aRequestId Request ID to echo back
         * @param aSuccess Whether the command succeeded
         * @param aError Error message (optional, null if success)
         * @param aOutBuffer Output buffer for encoded message
         * @return Size of encoded message, 0 on failure
         */
        static size_t EncodeAck(
            uint32_t aRequestId,
            bool aSuccess,
            const char* aError,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /**
         * @brief Encode an Error response
         * @param aRequestId Request ID to echo back
         * @param aCode Error code
         * @param aMessage Error message
         * @param aOutBuffer Output buffer for encoded message
         * @return Size of encoded message, 0 on failure
         */
        static size_t EncodeError(
            uint32_t aRequestId,
            int32_t aCode,
            const char* aMessage,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /**
         * @brief Encode a State broadcast message
         * @param aRequestId Request ID (0 for unsolicited broadcast)
         * @param aState Current furnace state data
         * @param aOutBuffer Output buffer for encoded message
         * @return Size of encoded message, 0 on failure
         */
        static size_t EncodeState(
            uint32_t aRequestId,
            const FurnaceStateData& aState,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /**
         * @brief Encode a ProfileListResponse
         * @param aRequestId Request ID to echo back
         * @param aProfiles Profiles to list
         * @param aVoltage Line voltage for the last runs' energy, or 0 if unknown
         * @param aOutBuffer Output buffer for encoded message
         * @return Size of encoded message, 0 on failure
         */
        static size_t EncodeProfileListResponse(
            uint32_t aRequestId,
            const Storage::ProfileList& aProfiles,
            float aVoltage,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /// Encode a profile's file name and text. Returns 0 on failure
        static size_t EncodeProfileContentResponse(
            uint32_t aRequestId,
            const char* aName,
            const Storage::ProfileContent& aContent,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /**
         * @brief Encode a PreferencesResponse
         * @param aRequestId Request ID to echo back
         * @param aJson JSON string content
         * @param aOutBuffer Output buffer for encoded message
         * @return Size of encoded message, 0 on failure
         */
        static size_t EncodePreferencesResponse(
            uint32_t aRequestId,
            const char* aJson,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /// The parts of a backup that aren't preferences or profiles. Returns the size, or 0 on failure
        static size_t EncodeBackupResponse(
            uint32_t aRequestId,
            const etl::string_view& aCalibration,
            const etl::string_view& someElements,
            const etl::string_view& someLastRuns,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /**
         * @brief Encode a DebugInfoResponse
         * @param aRequestId Request ID to echo back
         * @param aJson JSON string content
         * @param aOutBuffer Output buffer for encoded message
         * @return Size of encoded message, 0 on failure
         */
        static size_t EncodeDebugInfoResponse(
            uint32_t aRequestId,
            const char* aJson,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /// Encode a page of history. Returns 0 on failure
        static size_t EncodeHistoryResponse(
            uint32_t aRequestId,
            const Storage::HistoryStore& aHistory,
            const Storage::FurnaceClock::Startups& someStartups,
            const Storage::HistoryPage& aPage,
            bool aHasMore,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /// Encode the list of logs. Returns 0 on failure
        static size_t EncodeLogListResponse(
            uint32_t aRequestId,
            Storage::LogStore& aLogs,
            const Storage::FurnaceClock& aClock,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);

        /// Encode part of a log, starting at an offset. Returns 0 on failure
        static size_t EncodeLogContentResponse(
            uint32_t aRequestId,
            const char* aName,
            const Storage::FurnaceClock::Startups& someStartups,
            const LogPart& aContent,
            uint32_t aOffset,
            uint32_t aSize,
            etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer);
    };
} // namespace HeatTreatFurnace::Communication

#endif // HEATTREATFURNACE_COMMUNICATION_MESSAGE_CODEC_HPP
