Feature: Simulator Mode
  As a developer testing the frontend
  I want to know when I'm connected to a simulator
  So I can test time-accelerated scenarios

  Background:
    Given I am viewing the frontend
    And I am connected to the simulator

  Scenario: Simulator indicator is visible
    Then I should see a "SIMULATED" badge in the status bar
    And I should see a time scale slider

  Scenario: Time scale slider shows current value
    Given the simulator is running at 1x speed
    Then the time scale label should show "1.0x"

  Scenario: Adjust time scale via slider
    When I move the time scale slider to 10
    Then the time scale label should show "10.0x"
    And the simulator should receive a SetTimeScaleCommand with value 10.0

  Scenario: Time scale persists across page reloads
    Given the simulator is running at 5x speed
    When I reload the page
    Then the time scale slider should show 5
    And the time scale label should show "5.0x"

  Scenario: Simulator indicator hidden when connected to real device
    Given I am connected to a real ESP32 device
    Then I should not see the "SIMULATED" badge
    And I should not see the time scale slider

  Scenario: Change what the furnace is like
    When I open Conditions and change the room temperature, line voltage, element wear, heater power, warm-up heat, or a switching time
    Then the furnace should behave that way until I change it back
    And a value outside its limits should be replaced by the nearest one inside them
    And the room temperature should be in my chosen unit

  Scenario: Parts that switch too slowly
    Given an SSR or contactor takes longer to switch than Preferences allow
    When I hold a temperature
    Then the furnace should go to the Fault state with the code for that part

  Scenario: The lid switch or its wiring fails
    Given a profile is running
    When the lid switch chatters, or its wire breaks
    Then the run should pause
    And it should carry on once the switch works again
    But if K1's coil stays open while the lid reads closed, starting should give fault 401

  Scenario: Closing the lid just before the time limit
    Given the lid of a heating furnace has been open for almost 15 minutes
    When the lid closes
    Then heating should carry on

  Scenario: A furnace too weak for its profile
    Given the heater has half its normal power
    When I run a profile part way through and stop it early
    Then the chart should show where the furnace was catching up
    And the run time, the run log, and the last run should include that time

  Scenario: Worn elements bring a reminder to calibrate
    Given the current sensor is calibrated and the elements' normal current is learned
    When 5 runs in a row draw over 10% less current
    Then I should be reminded to recalibrate
    And dismissing the reminder should hide it, also after a reload

  Scenario: Start with the furnace hotter than the start temperature
    Given the room is warmer than the profile's start temperature
    When I start the profile with the furnace hot
    Then it should cool with the heat off, then run, although it can't cool to the start temperature

  Scenario: Chart uses simulated time for Now marker
    Given the simulator is running at 10x speed
    And the simulated time is 1 hour ahead of real time
    Then the "Now" marker on the chart should be at the simulated time
    And the chart data should align with simulated timestamps

  Scenario: Time acceleration affects profile execution
    Given a profile is loaded
    And the simulator is running at 25x speed
    When I start the profile
    Then the profile should progress 25 times faster than real time
    And the chart should update with accelerated data points

