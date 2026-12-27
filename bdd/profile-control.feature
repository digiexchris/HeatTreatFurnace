Feature: Profile Control
  As a user operating a furnace
  I want to load, start, and stop firing profiles
  So that I can control the firing process

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected

  @profile @load
  Scenario: Load a profile from sidebar
    Given no profile is currently loaded
    When I select "test-profile.json" from the profile dropdown in the sidebar
    And I click the "Load" button in the sidebar
    Then the dashboard should show "test-profile.json" as the loaded profile
    And the status badge should show "Ready"
    And the chart should display the profile line

  @profile @load @profiles-page
  Scenario: Load a profile from Profiles page
    Given I am on the Profiles view
    When I click the "Load" button for "test-profile.json"
    Then the dashboard should show "test-profile.json" as the loaded profile
    And the status badge should show "Ready"

  @profile @load @disabled-while-running
  Scenario: Cannot load profile while running
    Given a profile is currently running
    Then the profile dropdown in the sidebar should be disabled
    And the "Load" button in the sidebar should be disabled
    And all "Load" buttons on the Profiles page should be disabled
    And disabled load buttons should show a "not-allowed" cursor

  @profile @start
  Scenario: Start a loaded profile
    Given "test-profile.json" is loaded
    And I have pressed ON at the furnace
    When I click the "Start" button
    Then the power self-test should run
    And the status badge should show "Running"
    And the Start button should become disabled
    And the Start button should change to normal button color
    And the Stop button should be enabled

  @profile @start @disabled-while-running
  Scenario: Cannot start while already running
    Given a profile is currently running
    Then the "Start" button should be disabled
    And the "Start" button should have normal button styling (not green)

  @profile @stop
  Scenario: Stop a running profile
    Given a profile is currently running
    When I click the "Stop" button
    Then the status badge should show "Stopped"
    And no target temperature should be shown
    And the Start button should be re-enabled
    And the Start button should return to green styling
    And all Load buttons should be re-enabled

  @profile @stop @resume
  Scenario: Resume a stopped profile
    Given a profile was stopped partway through
    When I click the "Start" button
    Then the profile should continue from the same place

  @profile @stop @resume @manual-temp
  Scenario: A stopped profile keeps its place through a manual hold
    Given a profile was stopped partway through
    When I hold a manual temperature for a while
    And I go back to Profile mode and click the "Start" button
    Then the profile should continue from the same place

  @profile @stop @contactor
  Scenario: Switching the furnace off at its OFF button stops the run
    Given a profile is currently running
    When someone presses OFF at the furnace
    Then the status badge should show "Stopped"
    And it should not be a fault
    And the UI should say to press ON at the furnace

  @profile @mode
  Scenario: Changing mode stops heating and keeps the profile
    Given a profile is currently running
    When I set the mode to "Off"
    Then the heater should switch off
    When I set the mode to "Profile"
    Then the status badge should show "Stopped"

  @profile @load @mode
  Scenario: Loading a profile switches to Profile mode
    Given the mode is "Manual" and nothing is heating
    When I load a profile
    Then the status badge should show "Ready"
    And nothing should start heating

  @profile @load @manual-temp
  Scenario: Cannot load a profile during a manual hold
    Given the furnace is holding a manual temperature
    Then the "Load" button in the sidebar should be disabled

  @profile @start @contactor
  Scenario: Cannot start while the main contactor is open
    Given "test-profile.json" is loaded
    And nobody has pressed ON at the furnace
    Then the UI should say to press ON at the furnace
    And the "Start" button should be disabled
    And in Manual mode the "Hold Temperature" button should be disabled
    When someone presses ON at the furnace
    Then the "Start" button should be enabled

  @profile @stop @danger-style
  Scenario: Stop button has danger styling
    Then the "Stop" button should have danger styling (red/warning color)

  @profile @clear
  Scenario: Clear/unload a loaded profile
    Given "test-profile.json" is loaded
    And the profile is not running
    When I click the "Clear Profile" button
    Then the dashboard should show no loaded profile
    And the chart should remove the profile line overlay

  @profile @clear @disabled-while-running
  Scenario: Cannot clear profile while running
    Given a profile is currently running
    Then the "Clear Profile" button should be disabled

  @profile @manual-temp
  Scenario: Set manual target temperature
    Given no profile is running
    And I have pressed ON at the furnace
    When I set the mode to "Manual"
    And I enter "500" in the temperature input
    And I click the "Hold Temperature" button
    Then the target temperature should be set to 500°C
    And the furnace should begin heating toward 500°C

  @profile @execution @segments
  Scenario: Profile follows segment schedule
    Given "test-profile.json" is loaded with multiple segments
    When I start the profile
    Then the target temperature should follow the profile schedule
    And during ramp phases the target should gradually change
    And during dwell phases the target should hold steady
    And the step indicator should update as segments complete

  @profile @execution @ramp
  Scenario: Target temperature ramps between segments
    Given a profile is running
    And the current segment has a ramp phase
    Then the target temperature should interpolate from the previous target to the current target
    And the interpolation should be linear over the ramp duration

  @profile @execution @ramp @first-segment
  Scenario: First segment ramps from the profile's start temperature
    Given the furnace is at 50°C
    And a profile is loaded with a start temperature of 20°C and a first segment that has a ramp time
    When I start the profile
    Then the furnace should first go to within the wait setting of 20°C
    And the target should ramp linearly from 20°C to the first segment's target
    And the profile line on the chart should also start at 20°C

  @profile @execution @ramp @first-segment-instant
  Scenario: First segment with zero ramp time jumps to target
    Given the furnace is at 50°C
    And a profile is loaded with a first segment that has zero ramp time
    When I start the profile
    Then the target temperature should immediately jump to the first segment's target
    And the profile line on the chart should show a vertical line from 50°C to the target

  @profile @execution @dwell
  Scenario: Target temperature holds during dwell
    Given a profile is running
    And the current segment is in the dwell phase
    Then the target temperature should hold at the segment's target temperature
    And the target should not change until the dwell time completes

  @profile @execution @finish
  Scenario: Profile completes when all segments finish
    Given a profile is running
    When all segments have completed
    Then the status badge should show "Finished"
    And no target temperature should be shown
    And the furnace should begin cooling toward ambient temperature

  @profile @execution @step-indicator
  Scenario: Step indicator tracks progress
    Given a profile is running with 3 segments
    When segment 1 completes
    Then the step indicator should show "2 of 3"
    When segment 2 completes
    Then the step indicator should show "3 of 3"

  @profile @execution @low-temp
  Scenario: Power is limited while the furnace is cold
    Given the furnace is below 250°C
    When it heats toward 500°C
    Then the heater power should never be above 50%
    And above 250°C it may go to 100%

  @profile @execution @waiting
  Scenario: The profile clock waits for the furnace
    Given a profile ramps faster than the furnace can heat
    When the furnace is more than 25°C below the target
    Then the UI should say it's waiting for the furnace
    And the profile should continue by itself once the furnace is close
