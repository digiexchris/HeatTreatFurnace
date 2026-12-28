#include "Panel/PanelScreen.hpp"

#include "Panel/PanelFont.hpp"
#include "Text/Counting.hpp"

#include <etl/algorithm.h>

namespace HeatTreatFurnace::Panel
{
    namespace
    {
        constexpr std::uint32_t GLYPH_WIDTH = 5U;
        constexpr std::uint32_t GLYPH_HEIGHT = 8U;
        constexpr std::uint32_t LARGE_SCALE = 4U;

        [[nodiscard]] const Glyph& GetGlyph(char aLetter)
        {
            const etl::string_view letters(FONT_LETTERS);
            const std::size_t found = letters.find(aLetter);
            return FONT.at((found < letters.size()) ? found : letters.find('?'));
        }

        /// The Scale2x rule for one corner of a pixel: "near" is on the corner's side, "far" is opposite
        [[nodiscard]] bool Round(bool anIsOn, bool aNearX, bool aFarX, bool aNearY, bool aFarY)
        {
            const bool isCorner = (aNearX == aNearY) && (aNearX != aFarY) && (aNearY != aFarX);
            return isCorner ? aNearX : anIsOn;
        }

        /// Where a pixel of a doubled picture comes from. Pixels count from 1, so that 0 is outside
        struct Source
        {
            std::uint32_t middle;
            std::uint32_t near;
            std::uint32_t far;
        };

        [[nodiscard]] Source GetSource(std::uint32_t aPixel)
        {
            const std::uint32_t before = Text::Subtract(aPixel, 1U) / 2U;
            const std::uint32_t middle = Text::Next(before);
            const std::uint32_t after = Text::Next(middle);
            const bool isFirst = (aPixel % 2U) == 1U;
            return isFirst ? Source{middle, before, after} : Source{middle, after, before};
        }

        [[nodiscard]] bool IsGlyphOn(const Glyph& aGlyph, std::uint32_t aX, std::uint32_t aY)
        {
            const bool isInside = (aX > 0U) && (aX <= GLYPH_WIDTH) && (aY > 0U) && (aY <= GLYPH_HEIGHT);
            bool isOn = false;
            if (isInside)
            {
                const std::uint8_t column = aGlyph.at(static_cast<std::size_t>(Text::Subtract(aX, 1U)));
                const std::uint32_t pixels = column;
                isOn = ((pixels >> Text::Subtract(aY, 1U)) & 1U) != 0U;
            }
            return isOn;
        }

        [[nodiscard]] bool IsDoubleOn(const Glyph& aGlyph, std::uint32_t aX, std::uint32_t aY)
        {
            bool isOn = false;
            if ((aX > 0U) && (aY > 0U))
            {
                const Source x = GetSource(aX);
                const Source y = GetSource(aY);
                isOn = Round(IsGlyphOn(aGlyph, x.middle, y.middle), IsGlyphOn(aGlyph, x.near, y.middle), IsGlyphOn(aGlyph, x.far, y.middle),
                             IsGlyphOn(aGlyph, x.middle, y.near), IsGlyphOn(aGlyph, x.middle, y.far));
            }
            return isOn;
        }

        [[nodiscard]] bool IsLargeOn(const Glyph& aGlyph, std::uint32_t aX, std::uint32_t aY)
        {
            const Source x = GetSource(aX);
            const Source y = GetSource(aY);
            return Round(IsDoubleOn(aGlyph, x.middle, y.middle), IsDoubleOn(aGlyph, x.near, y.middle), IsDoubleOn(aGlyph, x.far, y.middle),
                         IsDoubleOn(aGlyph, x.middle, y.near), IsDoubleOn(aGlyph, x.middle, y.far));
        }

        [[nodiscard]] std::uint32_t GetWidth(const etl::string_view& aText)
        {
            return Text::Multiply(static_cast<std::uint32_t>(aText.size()), PanelScreen::LETTER_WIDTH);
        }

        [[nodiscard]] bool IsInside(std::uint32_t aX, std::uint32_t aY)
        {
            return (aX < PanelScreen::WIDTH) && (aY < PanelScreen::HEIGHT);
        }

        /// Of the byte with this pixel in it
        [[nodiscard]] std::size_t GetIndex(std::uint32_t aX, std::uint32_t aY)
        {
            const std::uint32_t before = Text::Multiply(aY / GLYPH_HEIGHT, PanelScreen::WIDTH);
            return static_cast<std::size_t>(Text::Add(before, aX));
        }
    }

    void PanelScreen::Clear()
    {
        myPixels.fill(0U);
        myText.clear();
        myIsCutOff = false;
    }

    void PanelScreen::Fill(std::uint32_t aLeft, std::uint32_t aTop, std::uint32_t aWidth, std::uint32_t aHeight, bool anIsOn)
    {
        const std::uint32_t right = etl::min(Text::Add(aLeft, aWidth), WIDTH);
        const std::uint32_t bottom = etl::min(Text::Add(aTop, aHeight), HEIGHT);
        for (std::uint32_t y = aTop; y < bottom; ++y)
        {
            for (std::uint32_t x = aLeft; x < right; ++x)
            {
                PrivSet(x, y, anIsOn);
            }
        }
    }

    void PanelScreen::Write(std::uint32_t aLeft, std::uint32_t aTop, const etl::string_view& aText, bool anIsOn)
    {
        std::uint32_t left = aLeft;
        for (const char letter : aText)
        {
            const Glyph& glyph = GetGlyph(letter);
            for (std::uint32_t y = 0U; y < GLYPH_HEIGHT; ++y)
            {
                for (std::uint32_t x = 0U; x < GLYPH_WIDTH; ++x)
                {
                    if (IsGlyphOn(glyph, Text::Next(x), Text::Next(y)))
                    {
                        PrivWritePixel(Text::Add(left, x), Text::Add(aTop, y), anIsOn);
                    }
                }
            }
            left = Text::Add(left, LETTER_WIDTH);
        }
        PrivRecord(aText);
    }

    void PanelScreen::WriteCentered(std::uint32_t aTop, const etl::string_view& aText, bool anIsOn)
    {
        Write(Text::Subtract(WIDTH, GetWidth(aText)) / 2U, aTop, aText, anIsOn);
    }

    void PanelScreen::WriteRight(std::uint32_t aTop, const etl::string_view& aText, bool anIsOn)
    {
        Write(Text::Subtract(WIDTH, GetWidth(aText)), aTop, aText, anIsOn);
    }

    std::uint32_t PanelScreen::WriteLarge(std::uint32_t aLeft, std::uint32_t aTop, const etl::string_view& aText)
    {
        constexpr std::uint32_t WIDE = GLYPH_WIDTH * LARGE_SCALE;
        constexpr std::uint32_t TALL = GLYPH_HEIGHT * LARGE_SCALE;
        std::uint32_t left = aLeft;
        for (const char letter : aText)
        {
            const Glyph& glyph = GetGlyph(letter);
            for (std::uint32_t y = 0U; y < TALL; ++y)
            {
                for (std::uint32_t x = 0U; x < WIDE; ++x)
                {
                    if (IsLargeOn(glyph, Text::Next(x), Text::Next(y)))
                    {
                        PrivWritePixel(Text::Add(left, x), Text::Add(aTop, y), true);
                    }
                }
            }
            left = Text::Add(left, LARGE_WIDTH);
        }
        PrivRecord(aText);
        return left;
    }

    void PanelScreen::Shift(std::uint32_t aRight, std::uint32_t aDown)
    {
        const PanelScreen old = *this;
        for (std::uint32_t y = 0U; y < HEIGHT; ++y)
        {
            for (std::uint32_t x = 0U; x < WIDTH; ++x)
            {
                const bool hasSource = (x >= aRight) && (y >= aDown);
                const bool isOldOn = old.IsOn(Text::Subtract(x, aRight), Text::Subtract(y, aDown));
                PrivSet(x, y, hasSource && isOldOn);
            }
        }
    }

    bool PanelScreen::IsOn(std::uint32_t aX, std::uint32_t aY) const
    {
        bool isOn = false;
        if (IsInside(aX, aY))
        {
            const std::uint8_t byte = myPixels.at(GetIndex(aX, aY));
            const std::uint32_t pixels = byte;
            isOn = ((pixels >> (aY % GLYPH_HEIGHT)) & 1U) != 0U;
        }
        return isOn;
    }

    const PanelScreen::Pixels& PanelScreen::GetPixels() const&
    {
        return myPixels;
    }

    etl::string_view PanelScreen::GetText() const&
    {
        return etl::string_view(myText);
    }

    bool PanelScreen::IsCutOff() const
    {
        return myIsCutOff;
    }

    void PanelScreen::PrivWritePixel(std::uint32_t aX, std::uint32_t aY, bool anIsOn)
    {
        myIsCutOff = myIsCutOff || (!IsInside(aX, aY));
        PrivSet(aX, aY, anIsOn);
    }

    void PanelScreen::PrivSet(std::uint32_t aX, std::uint32_t aY, bool anIsOn)
    {
        constexpr std::uint32_t FIRST_BIT = 1U;
        constexpr std::uint32_t ALL_BITS = 0xFFU;
        if (IsInside(aX, aY))
        {
            std::uint8_t& byte = myPixels.at(GetIndex(aX, aY));
            const std::uint32_t bit = FIRST_BIT << (aY % GLYPH_HEIGHT);
            const std::uint32_t others = static_cast<std::uint32_t>(byte) & (ALL_BITS ^ bit);
            byte = static_cast<std::uint8_t>(anIsOn ? (others | bit) : others);
        }
    }

    void PanelScreen::PrivRecord(const etl::string_view& aText)
    {
        for (const char letter : aText)
        {
            if (letter == DEGREE)
            {
                (void)myText.append("\xC2\xB0"); // The degree sign in UTF-8
            }
            else
            {
                myText.push_back(letter);
            }
        }
        myText.push_back('\n');
    }
}
