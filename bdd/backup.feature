Feature: Backup
  As a furnace owner
  I want everything I've set up and measured in one file
  So that I can put it all back after a mistake, or on a new controller

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected
    And I am on the Preferences view

  @backup @download
  Scenario: Download a backup
    When I click the "Download Backup" button
    Then the browser should download one file with today's date in its name
    And it should hold the preferences, every profile, the sensor calibration, the element current curve, and each profile's last run
    And it should not hold passwords

  @backup @restore
  Scenario: Restore a backup
    Given I have changed preferences and deleted and edited profiles since the backup
    When I choose the file with the "Restore Backup" button
    Then everything in it should be put back at once, with nothing to approve or save
    And profiles that aren't in it should be kept
    And the page should say what was restored

  @backup @restore @refused
  Scenario: Refuse a bad backup without changing anything
    When I choose a file that isn't a backup, is damaged, or has a value outside its limits
    Then the page should say what's wrong
    And nothing should change on the furnace

  @backup @restore @heating
  Scenario: Refuse to restore while heating
    Given a profile is running
    When I choose a backup file
    Then the page should say to press Stop first
    And the profile should keep running, and nothing should change
