Feature: Front Panel
  As an operator at the furnace, with no computer
  I want a screen, a knob, and START and STOP buttons
  So that I can run profiles without the web page

  Background:
    Given the simulator shows a stand-in for the front panel on its own page

  Scenario: Open the front panel from the simulator controls
    When I follow "Front Panel" on the web page
    Then the front panel should open in a new tab
    And it should show that the mode is Off, and how to open the menu

  Scenario: Load a profile and run it from the front panel
    When I load a profile with the knob
    And I press START
    Then it should ask me before heating
    When I press START again
    Then the profile should run
    And the web page should show it too
    When I press STOP
    Then the heat should stop at once

  Scenario: Jump to another point from the front panel
    Given a profile is running
    When I choose "Jump to a point" and turn the knob
    Then the run should carry on as it was until I confirm with START
    And then it should carry on from the point I chose

  Scenario: The front panel goes back to its main screen by itself
    Given "Seconds before the panel goes back to its main screen" is 5 in Preferences
    When I open the menu on the front panel and leave it alone
    Then the main screen should be back after 5 seconds

  Scenario: The front panel says why it can't start
    Given main power is off
    When I press START on the front panel
    Then it should tell me to press ON
    And nothing should heat
