#include "Sensors/ThermocoupleCurve.hpp"

#include <etl/algorithm.h>
#include <etl/array.h>

#include <cmath>

namespace HeatTreatFurnace::Sensors
{
    namespace
    {
        constexpr std::size_t MAX_TERMS = 15U;

        /// Part of a type's curve: millivolts as a polynomial of the temperature, lowest power first
        struct Segment
        {
            ThermocoupleType type;
            double maxTemp;
            etl::array<double, MAX_TERMS> terms;
        };

        /// NIST Standard Reference Database 60, in order of temperature for each type
        constexpr etl::array<Segment, 16U> SEGMENTS{{
            {ThermocoupleType::K, 0.000, {0.0, 3.945012802500e-02, 2.362237359800e-05, -3.285890678400e-07, -4.990482877700e-09,
                -6.750905917300e-11, -5.741032742800e-13, -3.108887289400e-15, -1.045160936500e-17, -1.988926687800e-20,
                -1.632269748600e-23}},
            {ThermocoupleType::K, 1372.000, {-1.760041368600e-02, 3.892120497500e-02, 1.855877003200e-05, -9.945759287400e-08, 3.184094571900e-10,
                -5.607284488900e-13, 5.607505905900e-16, -3.202072000300e-19, 9.715114715200e-23, -1.210472127500e-26}},
            {ThermocoupleType::J, 760.000, {0.0, 5.038118781500e-02, 3.047583693000e-05, -8.568106572000e-08, 1.322819529500e-10,
                -1.705295833700e-13, 2.094809069700e-16, -1.253839533600e-19, 1.563172569700e-23}},
            {ThermocoupleType::J, 1200.000, {2.964562568100e+02, -1.497612778600e+00, 3.178710392400e-03, -3.184768670100e-06, 1.572081900400e-09,
                -3.069136905600e-13}},
            {ThermocoupleType::N, 0.000, {0.0, 2.615910596200e-02, 1.095748422800e-05, -9.384111155400e-08, -4.641203975900e-11,
                -2.630335771600e-12, -2.265343800300e-14, -7.608930079100e-17, -9.341966783500e-20}},
            {ThermocoupleType::N, 1300.000, {0.0, 2.592939460100e-02, 1.571014188000e-05, 4.382562723700e-08, -2.526116979400e-10,
                6.431181933900e-13, -1.006347151900e-15, 9.974533899200e-19, -6.086324560700e-22, 2.084922933900e-25,
                -3.068219615100e-29}},
            {ThermocoupleType::R, 1064.180, {0.0, 5.289617297650e-03, 1.391665897820e-05, -2.388556930170e-08, 3.569160010630e-11,
                -4.623476662980e-14, 5.007774410340e-17, -3.731058861910e-20, 1.577164823670e-23, -2.810386252510e-27}},
            {ThermocoupleType::R, 1664.500, {2.951579253160e+00, -2.520612513320e-03, 1.595645018650e-05, -7.640859475760e-09, 2.053052910240e-12,
                -2.933596681730e-16}},
            {ThermocoupleType::R, 1768.100, {1.522321182090e+02, -2.688198885450e-01, 1.712802804710e-04, -3.458957064530e-08, -9.346339710460e-15}},
            {ThermocoupleType::S, 1064.180, {0.0, 5.403133086310e-03, 1.259342897400e-05, -2.324779686890e-08, 3.220288230360e-11,
                -3.314651963890e-14, 2.557442517860e-17, -1.250688713930e-20, 2.714431761450e-24}},
            {ThermocoupleType::S, 1664.500, {1.329004440850e+00, 3.345093113440e-03, 6.548051928180e-06, -1.648562592090e-09, 1.299896051740e-14}},
            {ThermocoupleType::S, 1768.100, {1.466282326360e+02, -2.584305167520e-01, 1.636935746410e-04, -3.304390469870e-08, -9.432236906120e-15}},
            {ThermocoupleType::T, 0.000, {0.0, 3.874810636400e-02, 4.419443434700e-05, 1.184432310500e-07, 2.003297355400e-08,
                9.013801955900e-10, 2.265115659300e-11, 3.607115420500e-13, 3.849393988300e-15, 2.821352192500e-17,
                1.425159477900e-19, 4.876866228600e-22, 1.079553927000e-24, 1.394502706200e-27, 7.979515392700e-31}},
            {ThermocoupleType::T, 400.000, {0.0, 3.874810636400e-02, 3.329222788000e-05, 2.061824340400e-07, -2.188225684600e-09,
                1.099688092800e-11, -3.081575877200e-14, 4.547913529000e-17, -2.751290167300e-20}},
            {ThermocoupleType::E, 0.000, {0.0, 5.866550870800e-02, 4.541097712400e-05, -7.799804868600e-07, -2.580016084300e-08,
                -5.945258305700e-10, -9.321405866700e-12, -1.028760553400e-13, -8.037012362100e-16, -4.397949739100e-18,
                -1.641477635500e-20, -3.967361951600e-23, -5.582732872100e-26, -3.465784201300e-29}},
            {ThermocoupleType::E, 1000.000, {0.0, 5.866550871000e-02, 4.503227558200e-05, 2.890840721200e-08, -3.305689665200e-10,
                6.502440327000e-13, -1.919749550400e-16, -1.253660049700e-18, 2.148921756900e-21, -1.438804178200e-24,
                3.596089948100e-28}},
        }};

        /// Above 0 C, type K has an extra term
        [[nodiscard]] double GetExtra(ThermocoupleType aType, double aTemp)
        {
            constexpr double SIZE = 0.1185976;
            constexpr double WIDTH = -1.183432e-4;
            constexpr double CENTRE = 126.9686;
            double extra = 0.0;
            if ((aType == ThermocoupleType::K) && (aTemp > 0.0))
            {
                const double distance = aTemp - CENTRE;
                extra = SIZE * std::exp(WIDTH * distance * distance);
            }
            return extra;
        }

        /// Below this, the curve is too flat to be useful
        [[nodiscard]] double GetLowest(ThermocoupleType aType)
        {
            const bool isPlatinum = (aType == ThermocoupleType::R) || (aType == ThermocoupleType::S);
            return isPlatinum ? -50.0 : -200.0;
        }

        [[nodiscard]] double GetHighest(ThermocoupleType aType)
        {
            double highest = 0.0;
            for (const Segment& segment : SEGMENTS)
            {
                highest = (segment.type == aType) ? segment.maxTemp : highest;
            }
            return highest;
        }
    }

    double ToMillivolts(ThermocoupleType aType, double aTemp)
    {
        const double temp = std::isfinite(aTemp) ? etl::clamp(aTemp, GetLowest(aType), GetHighest(aType)) : GetHighest(aType);
        const Segment* found = nullptr;
        for (const Segment& segment : SEGMENTS)
        {
            if ((found == nullptr) && (segment.type == aType) && (temp <= segment.maxTemp))
            {
                found = &segment;
            }
        }

        double millivolts = std::nan("");
        if (found != nullptr)
        {
            millivolts = GetExtra(aType, temp);
            double power = 1.0;
            for (const double term : found->terms)
            {
                millivolts += term * power;
                power *= temp;
            }
        }
        return millivolts;
    }

    double ToTemperature(ThermocoupleType aType, double aMillivolts)
    {
        // Halves the range each time, down to less than 0.001 C
        constexpr std::uint32_t STEPS = 22U;
        double low = GetLowest(aType);
        double high = GetHighest(aType);
        const double wanted = std::isfinite(aMillivolts) ? aMillivolts : ToMillivolts(aType, high);
        for (std::uint32_t step = 0U; step < STEPS; ++step)
        {
            const double middle = (low + high) / 2.0;
            if (ToMillivolts(aType, middle) < wanted)
            {
                low = middle;
            }
            else
            {
                high = middle;
            }
        }
        return (low + high) / 2.0;
    }

    float GetMaxTemp(ThermocoupleType aType)
    {
        float maxTemp = 0.0F;
        switch (aType)
        {
        case ThermocoupleType::K:
            maxTemp = 1350.0F;
            break;
        case ThermocoupleType::J:
            maxTemp = 760.0F; // Its iron wire changes above this
            break;
        case ThermocoupleType::N:
            maxTemp = 1300.0F;
            break;
        case ThermocoupleType::R:
        case ThermocoupleType::S:
            maxTemp = 1600.0F;
            break;
        case ThermocoupleType::B:
            maxTemp = 1700.0F;
            break;
        case ThermocoupleType::T:
            maxTemp = 400.0F;
            break;
        case ThermocoupleType::E:
            maxTemp = 1000.0F;
            break;
        default:
            break;
        }
        return maxTemp;
    }
}
