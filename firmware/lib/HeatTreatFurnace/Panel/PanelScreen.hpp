#ifndef HEATTREATFURNACE_PANEL_PANEL_SCREEN_HPP
#define HEATTREATFURNACE_PANEL_PANEL_SCREEN_HPP

#include <etl/array.h>
#include <etl/string.h>
#include <etl/string_view.h>

#include <cstdint>

namespace HeatTreatFurnace::Panel
{
    /// The picture on a 128 by 64 one-color screen. Drawing outside it does nothing
    class PanelScreen
    {
    public:
        static constexpr std::uint32_t WIDTH = 128U;
        static constexpr std::uint32_t HEIGHT = 64U;
        static constexpr std::uint32_t LETTER_WIDTH = 6U;
        static constexpr std::uint32_t LARGE_WIDTH = 24U;
        static constexpr std::size_t LINE_LENGTH = 21U; ///< Letters that fit across the screen
        /// As the SSD1306 stores it: 8 rows of 128 bytes, each byte 8 pixels tall with the top one in the lowest bit
        using Pixels = etl::array<std::uint8_t, 1024U>;
        using Transcript = etl::string<400>;

        void Clear();
        void Fill(std::uint32_t aLeft, std::uint32_t aTop, std::uint32_t aWidth, std::uint32_t aHeight, bool anIsOn = true);

        /// Letters are 7 pixels tall, or 8 for those that go below the line
        void Write(std::uint32_t aLeft, std::uint32_t aTop, const etl::string_view& aText, bool anIsOn = true);
        void WriteCentered(std::uint32_t aTop, const etl::string_view& aText, bool anIsOn = true);
        void WriteRight(std::uint32_t aTop, const etl::string_view& aText, bool anIsOn = true);
        /// Four times the size, with smoothed corners. Returns where the text ends
        std::uint32_t WriteLarge(std::uint32_t aLeft, std::uint32_t aTop, const etl::string_view& aText);

        /// Move the whole picture. What goes past the edge is lost
        void Shift(std::uint32_t aRight, std::uint32_t aDown);

        [[nodiscard]] bool IsOn(std::uint32_t aX, std::uint32_t aY) const;
        [[nodiscard]] const Pixels& GetPixels() const&;
        void GetPixels() const&& = delete;
        /// Everything written since Clear, one piece per line, for tests and screen readers
        [[nodiscard]] etl::string_view GetText() const&;
        void GetText() const&& = delete;
        /// Something was written that didn't fit
        [[nodiscard]] bool IsCutOff() const;

    private:
        /// Part of a letter, which has to be on the screen
        void PrivWritePixel(std::uint32_t aX, std::uint32_t aY, bool anIsOn);
        void PrivSet(std::uint32_t aX, std::uint32_t aY, bool anIsOn);
        void PrivRecord(const etl::string_view& aText);

        Pixels myPixels{};
        Transcript myText;
        bool myIsCutOff = false;
    };
}

#endif // HEATTREATFURNACE_PANEL_PANEL_SCREEN_HPP
