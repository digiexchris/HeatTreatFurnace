#ifndef HEATTREATFURNACE_PANEL_FRONT_PANEL_HPP
#define HEATTREATFURNACE_PANEL_FRONT_PANEL_HPP

#include "Control/Mailbox.hpp"
#include "Control/ProfileRunner.hpp"
#include "Log/LogService.hpp"
#include "Panel/PanelInput.hpp"
#include "Panel/PanelScreen.hpp"
#include "Panel/PanelText.hpp"
#include "Settings/PreferencesStore.hpp"
#include "Storage/ProfileStore.hpp"

#include <etl/queue.h>

#include <optional>

namespace HeatTreatFurnace::Panel
{
    /**
     * @brief The screen, knob, and two buttons on the furnace
     *
     * It sends the same commands as the web page, and offers only what the control loop allows. Heat can only begin with
     * two separate presses of START. Everything here runs on the network task: pass on the operator's events as they
     * happen, and call Update a few times a second.
     */
    class FrontPanel
    {
    public:
        /// On every command, so that its answer comes back here
        static constexpr std::uint32_t TICKET = 0xFFFFFFFEU;

        struct Services
        {
            Control::Mailbox& mailbox;
            Storage::ProfileStore& profiles;
            const Settings::PreferencesStore& preferences;
            Log::LogService& logger;
        };

        explicit FrontPanel(const Services& someServices);

        /// Any time since startup, in real time
        void Handle(const PanelEvents& someEvents, Control::Millis aNow);
        void Update(Control::Millis aNow);
        void OnReply(const Control::Reply& aReply);

        /// How to find the web page
        void SetNetwork(const etl::string_view& aName, const etl::string_view& anAddress, const etl::string_view& aStatus);

        void Draw(PanelScreen& aScreen) const;
        /// Untouched for a while, so show the picture at low brightness
        [[nodiscard]] bool IsDimmed() const;

    private:
        enum class View : std::uint8_t
        {
            Main,
            Menu,
            Profiles,
            Mode,
            Point,
            Hold,
            Confirm,
            Info
        };

        enum class Item : std::uint8_t
        {
            ClearFault,
            Point,
            Load,
            Clear,
            Hold,
            Mode,
            Info,
            ModeOff,
            ModeProfile,
            ModeManual,
            Back
        };

        using Items = etl::vector<Item, 8U>;

        enum class Direction : std::uint8_t
        {
            Level,
            Up,
            Down
        };

        struct MainText
        {
            LineText title;
            LineText right;
            LineText upper;
            LineText lower;
            bool isAlert = false;
            bool hasArrow = false;
            Direction direction = Direction::Level;
        };

        // Input
        void PrivPressKnob();
        /// Clicks of the knob in one direction
        void PrivTurn(std::uint32_t aCount, bool anIsRight);
        void PrivStart();
        void PrivStop();
        void PrivChoose(Item anItem);
        void PrivChooseProfile();
        void PrivAsk();
        void PrivConfirm();
        void PrivShow(View aView);
        void PrivOpenHold();
        void PrivOpenProfiles();
        /// Something else changed what the menu offers
        void PrivCheckItem();
        void PrivTurnPoint(std::uint32_t aCount, bool anIsRight);
        void PrivTurnHold(std::uint32_t aCount, bool anIsRight);

        // Commands
        /// Returns false, and says so on the screen, if there's no room for it
        bool PrivTrySubmit(Control::Command aCommand);
        void PrivSubmit(const Control::Command& aCommand);
        void PrivSubmit(Control::CommandId anId);
        /// Send the second one only if the first is accepted
        void PrivSubmitBoth(const Control::Command& aFirst, const Control::Command& aSecond);
        void PrivRefuse(const Control::Reply& aReply, Control::CommandId aCommand);
        void PrivShowMessage(const char* aTitle, const etl::string_view& aText);

        // State
        [[nodiscard]] bool PrivIsAllowed(Control::CommandId anId) const;
        [[nodiscard]] bool PrivIsActive() const;
        [[nodiscard]] bool PrivIsManual() const;
        void PrivGetItems(Items& someItems) const;
        [[nodiscard]] Furnace::TempUnit PrivGetUnit() const;
        /// These are in seconds from the start of the profile
        [[nodiscard]] std::uint32_t PrivGetPlace() const;
        [[nodiscard]] std::uint32_t PrivGetLength() const;
        [[nodiscard]] float PrivGetTargetAt(std::uint32_t aTime) const;
        [[nodiscard]] float PrivGetHoldTarget() const;
        [[nodiscard]] bool PrivIsTooOld() const;

        // Drawing
        void PrivDrawMain(PanelScreen& aScreen) const;
        void PrivDrawFault(PanelScreen& aScreen) const;
        void PrivDescribe(MainText& aText) const;
        void PrivDescribeRun(MainText& aText) const;
        void PrivDescribeHold(MainText& aText) const;
        void PrivDescribeIdle(MainText& aText) const;
        void PrivDrawItems(PanelScreen& aScreen) const;
        void PrivDrawProfiles(PanelScreen& aScreen) const;
        void PrivDrawPoint(PanelScreen& aScreen) const;
        void PrivDrawHold(PanelScreen& aScreen) const;
        void PrivDrawConfirm(PanelScreen& aScreen) const;
        void PrivDrawInfo(PanelScreen& aScreen) const;
        [[nodiscard]] static Direction PrivGetDirection(float aFrom, float aTo);
        static void PrivDrawArrow(PanelScreen& aScreen, std::uint32_t aLeft, Direction aDirection);
        void PrivAppendFor(etl::istring& aText, const char* aMessage) const;

        Services myServices;
        Control::Snapshot mySnapshot;
        Control::ProfileRunner myPlan; ///< A copy of the loaded profile, for looking ahead
        Furnace::Profile myProfile; ///< Only while reading one, because it is too large for a task's stack
        Storage::ProfileNames myNames;
        etl::queue<Control::CommandId, Control::Mailbox::MAX_COMMANDS> mySent;
        std::optional<Control::Command> myFollowing; ///< Waits for the last command sent to be accepted
        etl::string<160> myMessage; ///< Shown instead of the view, until something is pressed
        LineText myMessageTitle;
        LineText myName;
        LineText myAddress;
        LineText myStatus;
        Control::Millis myNow{0};
        Control::Millis myInputTime{0};
        Control::Millis myViewTime{0}; ///< When the view was opened
        Control::Millis myTurnTime{0};
        std::uint32_t myPoint = 0U; ///< Chosen in the Point view, in seconds from the start of the profile
        std::uint32_t myHoldTemp = 0U; ///< Chosen in the Hold view, in the operator's unit
        std::uint32_t myPlanNumber = 0U; ///< Of the profile in myPlan
        std::uint32_t myViewProfile = 0U; ///< The profile loaded when the view was opened
        std::uint32_t myRow = 0U; ///< Selected in the list of profiles
        Control::FaultCode myFault = Control::FaultCode::None;
        View myView = View::Main;
        Item myItem = Item::Back;
        bool myIsPointMoved = false;
        bool myIsHoldAsked = false; ///< The Confirm view is about a manual hold, not a run
        bool myWasActive = false; ///< Heating or paused when the view was opened
        bool myIsStopWaiting = false; ///< There was no room for it yet
    };
}

#endif // HEATTREATFURNACE_PANEL_FRONT_PANEL_HPP
