#include <doctest/doctest.h>
#include "Sensors/Debouncer.hpp"

namespace HeatTreatFurnace::Test
{
    using Sensors::Debouncer;
    using namespace std::chrono_literals;

    namespace
    {
        /// Samples it every millisecond, and returns how many changes it reported
        int Hold(Debouncer& aContact, bool anIsClosed, int aTime)
        {
            int changes = 0;
            for (int i = 0; i < aTime; ++i)
            {
                changes += aContact.Update(anIsClosed, 1ms) ? 1 : 0;
            }
            return changes;
        }
    }

    TEST_CASE("Debouncer: a change counts once it has lasted 20 ms, and is reported once")
    {
        for (const bool start : {false, true})
        {
            Debouncer contact{start};
            CHECK(contact.IsClosed() == start);
            CHECK(Hold(contact, !start, 19) == 0);
            CHECK(contact.IsClosed() == start);
            CHECK(contact.Update(!start, 1ms));
            CHECK(contact.IsClosed() == !start);
            CHECK(Hold(contact, !start, 100) == 0);
        }
    }

    TEST_CASE("Debouncer: bounce starts the wait again")
    {
        Debouncer contact{true};
        for (int bounce = 0; bounce < 10; ++bounce)
        {
            CHECK(Hold(contact, false, 19) == 0);
            CHECK(Hold(contact, true, 1) == 0);
        }
        CHECK(contact.IsClosed());
        CHECK(Hold(contact, false, 20) == 1);
        CHECK(!contact.IsClosed());
    }
}
