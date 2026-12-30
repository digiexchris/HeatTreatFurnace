#include "Sensors/Thermocouple.hpp"

#include "Text/Counting.hpp"

namespace HeatTreatFurnace::Sensors
{
    using Control::Millis;

    namespace
    {
        constexpr std::uint8_t WRITE = 0x80U; ///< Added to the MAX31856's register number
    }

    Thermocouple::Thermocouple(ISpiDevice& aDevice)
        : myDevice(aDevice)
    {
        mySample.isValid = true; // Nothing has been tried yet
    }

    void Thermocouple::Configure(const SensorConfig& aConfig)
    {
        constexpr std::uint8_t MAX31855_MODE = 0U;
        constexpr std::uint8_t MAX31856_MODE = 1U;
        constexpr Millis MAX31855_POWER_UP{200};
        const bool isMax31856 = aConfig.chip == SensorChip::Max31856;
        myConfig = aConfig;
        myAge = Millis{0};
        myIsStarting = true;
        mySample.error = Control::SensorError::None;
        mySample.isValid = myDevice.SetMode(isMax31856 ? MAX31856_MODE : MAX31855_MODE);

        if (isMax31856)
        {
            PrivWait(Step::Stop, Millis{0});
        }
        else
        {
            PrivWait(Step::Read, MAX31855_POWER_UP);
        }
    }

    void Thermocouple::Update(Millis anElapsed)
    {
        // The longest a measurement takes: at 50 Hz, 185, 44 to check for an open circuit, and 3 more to average at 40 each
        constexpr Millis MAX31856_TIME{350};
        myAge = myIsStarting ? Millis{0} : (myAge + anElapsed);
        myWait -= anElapsed;

        if (myWait.count() <= 0)
        {
            switch (myStep)
            {
            case Step::Stop:
                mySample.isValid = PrivStop();
                PrivWait(Step::Send, MAX31856_TIME);
                break;
            case Step::Send:
                mySample.isValid = PrivSend();
                PrivWait(Step::Start, Millis{0});
                break;
            case Step::Start:
                mySample.isValid = PrivStart();
                PrivWait(Step::Read, MAX31856_TIME);
                break;
            case Step::Read:
            default:
                PrivRead();
                break;
            }
        }
    }

    void Thermocouple::PrivWait(Step aNextStep, Millis aTime)
    {
        myStep = aNextStep;
        myWait = aTime;
    }

    void Thermocouple::PrivRead()
    {
        const Sample sample = (myConfig.chip == SensorChip::Max31856) ? PrivReadMax31856() : PrivReadMax31855();
        mySample.isValid = sample.isValid;
        mySample.error = sample.error;
        myIsStarting = false;
        myHasAnswered = true;

        if (sample.isValid)
        {
            mySample.temp = sample.temp + myConfig.offset;
            mySample.boardTemp = sample.boardTemp;
            myAge = Millis{0};
        }
    }

    Sample Thermocouple::PrivReadMax31855()
    {
        const Max31855Data nothing{};
        Max31855Data data{};
        const bool isRead = myDevice.Transfer(etl::span<const std::uint8_t>(nothing), etl::span<std::uint8_t>(data));
        return isRead ? DecodeMax31855(data, myConfig.type) : Sample{};
    }

    Sample Thermocouple::PrivReadMax31856()
    {
        // One transfer, so that everything is from the same measurement. The register number is sent first, then ignored
        const etl::array<std::uint8_t, MAX31856_REGISTERS + 1U> request{};
        etl::array<std::uint8_t, MAX31856_REGISTERS + 1U> answer{};
        Max31856Data data{};
        Sample sample;
        const bool isRead = myDevice.Transfer(etl::span<const std::uint8_t>(request), etl::span<std::uint8_t>(answer));
        std::size_t index = 0U;
        for (std::uint8_t& byte : data)
        {
            index = Text::Next(index);
            byte = answer.at(index);
        }

        const bool hasSettings = HasMax31856Settings(data, GetMax31856Settings(myConfig));
        if (isRead && hasSettings)
        {
            sample = DecodeMax31856(data, myConfig.type);
        }
        else
        {
            PrivWait(Step::Stop, Millis{0});
        }

        return sample;
    }

    bool Thermocouple::PrivStop()
    {
        const etl::array<std::uint8_t, 2U> request{{WRITE, GetMax31856Stopped(myConfig)}};
        etl::array<std::uint8_t, 2U> ignored{};
        return myDevice.Transfer(etl::span<const std::uint8_t>(request), etl::span<std::uint8_t>(ignored));
    }

    bool Thermocouple::PrivSend()
    {
        // All but the first setting, which starts it measuring
        Max31856Settings request = GetMax31856Settings(myConfig);
        request.at(0U) = static_cast<std::uint8_t>(WRITE + 1U);
        Max31856Settings ignored{};
        return myDevice.Transfer(etl::span<const std::uint8_t>(request), etl::span<std::uint8_t>(ignored));
    }

    bool Thermocouple::PrivStart()
    {
        const Max31856Settings settings = GetMax31856Settings(myConfig);
        const etl::array<std::uint8_t, 2U> request{{WRITE, settings.at(0U)}};
        etl::array<std::uint8_t, 2U> ignored{};
        return myDevice.Transfer(etl::span<const std::uint8_t>(request), etl::span<std::uint8_t>(ignored));
    }

    bool Thermocouple::HasAnswered() const
    {
        return myHasAnswered;
    }

    float Thermocouple::GetTemp() const
    {
        return mySample.temp;
    }

    float Thermocouple::GetBoardTemp() const
    {
        return mySample.boardTemp;
    }

    Millis Thermocouple::GetAge() const
    {
        return myAge;
    }

    bool Thermocouple::IsValid() const
    {
        return mySample.isValid;
    }

    Control::SensorError Thermocouple::GetError() const
    {
        return mySample.error;
    }
}
