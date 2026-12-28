Feature: Safety
  As a user operating a furnace, often from another building
  I want the furnace to switch itself off when something is wrong, and to stay off
  So that a failed part can't cause a runaway

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected

  @safety @self-test
  Scenario Outline: The power self-test finds a failed part before heating
    Given <part> has failed
    And I have pressed ON at the furnace
    When I start a profile
    Then the furnace should go to the Fault state with code <code>
    And it should never have started heating

    Examples:
      | part            | code |
      | the SSR         | 301  |
      | an element      | 302  |

  @safety @contactor
  Scenario: K1 is stuck closed
    When K1 reads closed while it should be open
    Then the furnace should go to the Fault state with code 402

  @safety @panel
  Scenario: A front panel button is stuck when the furnace starts up
    Given START on the front panel has been pressed since startup
    Then the furnace should go to the Fault state with code 601
    And the fault can't be cleared until START is released

  @safety @ssr
  Scenario: The SSR sticks on while heating
    Given the furnace is heating
    When the SSR sticks on
    Then the first failed check should only log a warning
    And after 3 failed checks in a row the furnace should go to the Fault state with code 301

  @safety @trip
  Scenario: A fault opens both contactors
    Given a profile is running
    When the case overheats
    Then the furnace should go to the Fault state with code 103
    And the heater, K1, and K2 should all switch off
    When the case has cooled and I click "Clear Fault"
    Then the furnace should be Off, with the profile and its place kept
    And nothing should heat until someone presses ON at the furnace, chooses Profile, and clicks "Start"

  @safety @trip @contactor
  Scenario: K2 stays closed when a fault trips it
    Given a profile is running and K2 is welded closed
    When a fault trips
    Then the first fault should still be shown
    And it should be followed by code 403

  @safety @no-rise
  Scenario: The furnace thermocouple falls out of place
    Given the furnace is heating
    When the furnace temperature hasn't risen for 15 minutes at full power
    Then the furnace should go to the Fault state with code 104

  @safety @restart
  Scenario: A fault survives a restart
    Given the furnace is in the Fault state
    When the power is cut and comes back
    Then the furnace should still be in the Fault state with the same code
    And "Clear Fault" should lead to Off

  @safety @watchdog @esp32
  Scenario: The external watchdog has tripped
    Given the control task hung, so the watchdog latch dropped K2
    When the UI is connected again
    Then it should say to press RESET at the furnace
    And if the ESP32 has been running normally, it should suggest checking the watchdog's wiring

  @safety @lid
  Scenario: Opening the lid pauses a run, and closing it carries on
    Given a profile is running
    When the lid opens
    Then the heat should switch off at once
    And the state should be "Paused", with the time left before the run stops
    When the lid closes
    Then the power self-test should run
    And the profile should carry on from the same place without pressing Start
    But a run stopped while the lid was open should need Start

  @safety @lid
  Scenario: A lid left open too long ends the run
    Given a profile is paused because the lid is open
    When the lid has been open for 15 minutes
    Then the profile should be stopped, and keep its place
    And closing the lid should not start the heat
    And the hint should say why it stopped and how to carry on
