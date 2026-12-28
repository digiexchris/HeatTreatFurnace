Feature: Preferences Page
  As a user configuring the controller
  I want settings I can understand without reading its source code
  So that I can set it up for my own equipment

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected
    And I am on the Preferences view

  @preferences @display
  Scenario: Every preference has a plain name, a unit, and an explanation
    Then every preference the furnace has should be shown, everyday ones first
    And none should be labelled with its name in the settings file
    And each should have a "?" that opens with the mouse, a tap, or the keyboard
    And the explanation should give the allowed range and the name in the settings file
    And on/off settings should be switches, and choices should be lists

  @preferences @limits
  Scenario: The page and the furnace agree on the limits
    Then the page's limits for each preference should be the same as the firmware's

  @preferences @edit
  Scenario: Edit a preference value
    When I change the proportional gain to "25"
    Then it should be marked as changed
    When I click the "Save Preferences" button
    Then the preference should be saved on the furnace
    And the page should say so, without a pop-up

  @preferences @edit
  Scenario: Only what I changed is saved
    Given another browser has changed a different preference
    When I save my change
    Then the other browser's change should still be there

  @preferences @edit
  Scenario: Discard changes
    When I change a preference and click the "Discard Changes" button
    Then it should have its saved value again

  @preferences @limits
  Scenario: A wrong value is explained before it's sent
    When I enter a value outside the allowed range
    Then the page should give the range beside it
    And saving should be refused, and take me to it
    When two settings contradict each other
    Then the furnace's reason should use the names on the page

  @preferences @units
  Scenario: Preferences in °F
    Given I have chosen °F
    Then temperatures and differences should be shown in °F
    When I save the highest temperature as 2000
    Then the furnace should use 1093.333°C
    When I switch between °C and °F several times
    Then nothing should be marked as changed

  @preferences @pid-window
  Scenario: The PID window is recommended, not enforced
    Then I should see the range recommended for my SSR
    When I enter a window outside it
    Then I should see a warning for as long as it stays there
    And I should still be able to save it
    When I enter a slower SSR switching time
    Then the recommended range should change

  @preferences @password-toggle
  Scenario: Toggle password visibility
    Given I have typed a new Wi-Fi password, which is masked
    When I click the "Show" button beside it
    Then the password should be visible as plain text
    When I click it again
    Then the password should be masked again

  @preferences @download-config
  Scenario: Back up the preferences
    When I click the "Download Preferences" button
    Then the browser should download a file with today's date in its name
    And the file should contain the saved preferences, without passwords

  @preferences @upload-config
  Scenario: Put the preferences back from a backup
    Given I have changed the preferences since I downloaded them
    When I upload the file
    Then the page should show what differs as unsaved changes
    And nothing should change on the furnace until I save them
    When I click the "Save Preferences" button
    Then the preferences should be the same as when I downloaded them
    And the passwords should be unchanged

  @preferences @upload-config @refused
  Scenario: Upload a file that doesn't fit
    When I upload a file with no preferences in it
    Then the page should say so, and change nothing
    When I upload a file with a value outside its limits, an unknown setting, and others missing
    Then the page should explain each of them

  @preferences @save-error
  Scenario: Handle save error
    Given the WebSocket connection is lost
    When I try to save preferences
    Then an error message should be displayed
    And what I typed should still be there after reconnecting

  @preferences @heating
  Scenario: Control settings can't change while heating
    Given a profile is running
    When I change a control setting and click the "Save Preferences" button
    Then the furnace should refuse it, with a reason
    And the profile should keep running
