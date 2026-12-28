#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>

#include "mocks/LogBackend.hpp"
#include "MemoryFileStore.hpp"
#include "Storage/ElementStore.hpp"

#include <initializer_list>
#include <memory>

namespace HeatTreatFurnace::Test
{
    using trompeloeil::_;

    namespace
    {
        struct StoreFixture
        {
            MockLogBackend backend{Log::LogLevel::None};
            std::unique_ptr<trompeloeil::expectation> allowLog = NAMED_ALLOW_CALL(backend, WriteLog(_, _, _));
            Log::LogService logger{&backend};
            MemoryFileStore files;
            Control::ElementReport report;
            Storage::ElementStore store{files, logger};

            std::int32_t Finish(std::initializer_list<float> someDrifts)
            {
                for (const float drift : someDrifts)
                {
                    report.runDrift = drift;
                    ++report.runNumber;
                    ++report.changeNumber;
                    store.Update(report);
                }
                return store.GetNotice();
            }
        };
    }

    TEST_SUITE("Saved element current")
    {
        TEST_CASE("The drift is reported after 5 runs in a row that agree")
        {
            StoreFixture fixture;
            CHECK(fixture.Finish({-0.12F, -0.13F, -0.11F, -0.15F}) == 0);
            CHECK(fixture.Finish({-0.1F}) == -10);
            CHECK(fixture.Finish({-0.09F}) == 0);
            CHECK(fixture.Finish({-0.12F, -0.13F, -0.11F, -0.15F}) == 0);
            CHECK(fixture.Finish({-0.12F}) == -10);
            CHECK(fixture.Finish({0.12F}) == 0);
            CHECK(fixture.Finish({0.12F, 0.12F, 0.12F, 0.25F}) == 10);
        }

        TEST_CASE("Dismissed until the next step, which survives a restart")
        {
            StoreFixture fixture;
            CHECK(fixture.Finish({-0.12F, -0.12F, -0.12F, -0.12F, -0.12F}) == -10);
            fixture.store.Dismiss();
            CHECK(fixture.store.GetNotice() == 0);
            CHECK(fixture.Finish({-0.19F}) == 0);

            Storage::ElementStore after(fixture.files, fixture.logger);
            (void)after.Load();
            CHECK(after.GetNotice() == 0);
            Control::ElementReport report; // Its numbers start again
            for (int i = 0; i < 5; ++i)
            {
                CHECK(after.GetNotice() == 0);
                report.runDrift = -0.21F;
                ++report.runNumber;
                after.Update(report);
            }
            CHECK(after.GetNotice() == -20);
        }

        TEST_CASE("Calibrating again starts the drift again")
        {
            StoreFixture fixture;
            fixture.Finish({-0.12F, -0.12F, -0.12F, -0.12F, -0.12F});
            fixture.store.Dismiss();
            ++fixture.report.restartNumber;
            CHECK(fixture.Finish({0.0F, -0.12F, -0.12F, -0.12F, -0.12F}) == 0);
            CHECK(fixture.Finish({-0.12F}) == -10);
        }

        TEST_CASE("The bands come back, and nothing is written without a change")
        {
            StoreFixture fixture;
            CHECK(fixture.store.Load().at(3).current == 0.0F);
            fixture.store.Update(fixture.report);
            CHECK(fixture.files.writes["elements"] == 0);
            for (std::size_t i = 0; i < fixture.report.bands.size(); ++i)
            {
                fixture.report.bands.at(i) = {123.456F + static_cast<float>(i), 234.567F};
            }
            fixture.Finish({-0.123456F, 0.1F, 0.1F, 0.1F, 0.1F});
            const int writes = fixture.files.writes["elements"];
            fixture.store.Update(fixture.report);
            CHECK(fixture.files.writes["elements"] == writes);

            Storage::ElementStore after(fixture.files, fixture.logger);
            const Control::ElementBands bands = after.Load();
            CHECK(bands.at(27).current == doctest::Approx(150.456F));
            CHECK(bands.at(3).reference == doctest::Approx(234.567F));
        }

        TEST_CASE("A damaged file is ignored, and a full disk is tried again")
        {
            StoreFixture fixture;
            fixture.report.bands.at(3) = {20.0F, 20.0F};
            fixture.files.isWorking = false;
            fixture.Finish({-0.12F});
            fixture.files.isWorking = true;
            CHECK(fixture.files.files.count({Folder::State, "elements"}) == 0);
            fixture.store.Update(fixture.report);
            std::string& text = fixture.files.files.at({Folder::State, "elements"});
            CHECK(Storage::ElementStore(fixture.files, fixture.logger).Load().at(3).current == 20.0F);
            text[text.find("20.0")] = '9';
            CHECK(Storage::ElementStore(fixture.files, fixture.logger).Load().at(3).current == 0.0F);
        }
    }
}
