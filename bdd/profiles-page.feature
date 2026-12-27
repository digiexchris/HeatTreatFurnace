Feature: Profiles Page
  As a user managing firing profiles
  I want to view, edit, and manage my profiles
  So that I can create and modify firing schedules

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected
    And I am on the Profiles view

  @profiles @list
  Scenario: View list of profiles
    Then I should see a table of available profiles
    And each profile row should show:
      | column      | description                    |
      | Name        | Profile filename               |
      | Size        | File size in bytes             |
      | Last Run    | How long it took, and its energy, or "Not run yet" |
    And each profile row should have Load, Preview, Edit, and Delete buttons

  @profiles @preview
  Scenario: Preview a profile
    When I click the "Preview" button for "test-profile.json"
    Then a description row should appear below the profile row
    And a chart row should appear below the description row
    And the chart should display the temperature profile, starting from the profile's start temperature, or 20°C if it has none
    And the chart X-axis should show time in HH:MM format
    And the chart Y-axis should show temperature in °C

  @profiles @preview @toggle
  Scenario: Toggle preview off
    Given the preview for "test-profile.json" is open
    When I click the "Preview" button for "test-profile.json" again
    Then the description row should be hidden
    And the chart row should be hidden

  @profiles @preview @time-anchor
  Scenario: Preview chart time anchored to current time
    When I click the "Preview" button for "test-profile.json"
    Then the chart X-axis should start at the current time
    And subsequent time labels should be offset from current time

  @profiles @edit
  Scenario: Edit a profile
    When I click the "Edit" button for "test-profile.json"
    Then I should be navigated to the Editor view
    And the editor should display the profile content
    And the filename should be shown in the toolbar

  @profiles @delete
  Scenario: Delete a profile
    When I click the "Delete" button for "test-profile.json"
    Then a confirmation dialog should appear
    When I confirm the deletion
    Then "test-profile.json" should be removed from the list

  @profiles @delete @cancel
  Scenario: Cancel profile deletion
    When I click the "Delete" button for "test-profile.json"
    And I cancel the confirmation dialog
    Then "test-profile.json" should still be in the list

  @profiles @create
  Scenario: Create a new profile
    When I click the "New Profile" button
    Then a prompt should ask for the profile filename
    When I enter "my_profile.json" as the filename
    Then I should be navigated to the Editor view
    And the editor should contain a template JSON structure
