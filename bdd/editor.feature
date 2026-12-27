Feature: Profile Editor
  As a user creating or modifying firing profiles
  I want a form and a graph of the same profile
  So that I can write profiles without learning a file format

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected

  @editor @navigation
  Scenario: Navigate to editor from Profiles page
    Given I am on the Profiles view
    When I click the "Edit" button for "test-profile.json"
    Then I should be on the Editor view
    And the form should show the profile's name, description, start temperature, and steps
    And the graph should show a point at the end of each ramp and dwell

  @editor @new-profile
  Scenario: Create a new profile
    Given I am on the Profiles view
    When I click the "New Profile" button
    Then the editor should have one step, and an empty name
    And saving should be blocked until I enter a name
    When I enter a name and save
    Then the profile should be in the list

  @editor @save
  Scenario: Save changes to a profile
    Given I am editing "test-profile.json"
    When I change a target and click "Save Profile"
    Then the change should be saved on the furnace
    And I should be navigated back to the Profiles view

  @editor @steps
  Scenario: Add, remove, and reorder steps
    Given I am editing a profile
    When I add a step, move it up, and remove another
    Then the graph should follow
    And the last step can't be removed

  @editor @validation
  Scenario: Mistakes are explained beside the box
    Given I am editing a profile
    When I enter a temperature outside my limits, or a time that isn't a whole number
    Then a message beside the box should say what to enter
    And the Save Profile button should be disabled until it's fixed

  @editor @graph
  Scenario: Drag a point on the graph
    Given I am editing a profile
    When I drag a point up and to the right
    Then the target and time in the form should change
    And the points on either side should stay where they are
    And the point should stop at its neighbours and at the temperature limits

  @editor @graph @keyboard
  Scenario: Move a point with the keyboard
    Given a point on the graph is selected
    When I press the arrow keys
    Then the target should change by 5 degrees, or the time by 5 minutes

  @editor @units
  Scenario: Edit a profile in °F
    Given I am editing a profile that is in °C
    When I choose °F for the profile
    Then every number in the form should be converted
    And the profile should be saved in °F, with the same temperatures

  @editor @wait
  Scenario: A profile can have its own wait setting
    Given I am editing a profile that uses the default from Preferences
    When I turn the default off and enter 10 degrees
    Then the profile should be saved with its own value
    When I turn the default back on
    Then the profile should be saved without one

  @editor @start-temperature
  Scenario: Explain the start temperature
    Given I am editing a profile
    When I press the "?" beside the start temperature
    Then it should say to choose more than the highest room temperature

  @editor @replace
  Scenario: Ask before replacing another profile
    Given I am editing a profile
    When I give it the name of another profile and click "Save Profile"
    Then the button should ask me to confirm replacing it
    And the other profile should stay as it was until I do

  @editor @copy
  Scenario: Saving under a new name keeps the original
    Given I am editing "test-profile.json"
    When I change its name and save
    Then both profiles should be in the list

  @editor @upload
  Scenario: Upload a profile
    Given I am on the Profiles view
    When I upload a profile from my computer
    Then it should open in the editor to look over
    And nothing should be stored on the furnace until I click "Save Profile"

  @editor @upload @refused
  Scenario: Refuse a bad upload with the exact problem
    Given I am on the Profiles view
    When I upload a file with a mistake in it
    Then a message should say exactly what is wrong, the same as the furnace would
    And it should link to the file format

  @editor @download
  Scenario: Download a profile
    Given I am on the Profiles view
    When I click the "Download" button for "test-profile.json"
    Then the file should be saved to my computer, as it is on the furnace

  @editor @save @connection
  Scenario: Saving without a connection keeps the changes
    Given I have changed a profile
    And the connection is lost
    When I click "Save Profile"
    Then a message on the page should say it wasn't saved
    And my changes should still be there

  @editor @cancel
  Scenario: Cancel editing without changes
    Given I am editing "test-profile.json"
    And I have not made any changes
    When I click the "Discard Changes" button
    Then I should be navigated back to the Profiles view

  @editor @cancel @keep-editing
  Scenario: Keep editing after cancel prompt
    Given I am editing "test-profile.json"
    And I have made changes
    When I click the "Discard Changes" button
    And I cancel the discard confirmation dialog
    Then I should remain on the Editor view
    And my changes should still be present
    When I click it again and confirm
    Then I should be navigated back to the Profiles view
