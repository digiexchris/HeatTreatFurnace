Feature: System Page
  As the furnace's owner
  I want to see what each part of it is doing
  So that I can diagnose issues and update firmware

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected
    And I am on the System view

  @system @status
  Scenario: See what each part is doing
    Then I should see, each with an icon and words, the state of:
      | K2, K1, SSR, and lid                |
      | both thermocouples                  |
      | the current sensor                  |
      | the watchdog, on an ESP32           |
      | the last fault since startup        |
      | Wi-Fi, IP address, and clock        |
      | the firmware version                |
      | time since startup                  |
      | free storage and memory             |
    And anything the furnace can't tell should be left out
    When a part fails
    Then its line should say so, even after the fault is cleared

  @system @graphs
  Scenario: See recent readings
    Then I should see graphs of the element current for the last minute, and the temperature and Board Temp for the last hour
    And during a run, the element current shown should be the one while the SSR is on
    When the line voltage is entered and the current sensor is calibrated
    Then I should also see the energy used in each minute

  @system @websocket-log
  Scenario: message log is hidden by default
    Then the message log should not be visible
    And the "Show messages" checkbox should be unchecked

  @system @websocket-log @toggle
  Scenario: Toggle message log
    When I check the "Show messages" checkbox
    Then the message log should be visible
    And incoming messages should be displayed in the log
    When I uncheck the checkbox
    Then the log should be hidden

  @system @websocket-log @persistence
  Scenario: WebSocket log toggle state persists
    When I check the "Show messages" checkbox
    And I reload the page
    Then the checkbox should still be checked
    And the WebSocket log should be visible

  @system @firmware-update
  Scenario: Firmware update widget
    Then I should see a "Firmware Update" section
    And there should be a file input accepting .bin files
    And there should be an "Upload" button
    And there should be a warning about device restart

  @system @firmware-update @upload
  Scenario: Upload firmware
    When I select a .bin firmware file
    And I click the "Upload" button
    Then a confirmation dialog should appear
    When I confirm the upload
    Then the UI should say the update was successful and the furnace is rebooting
    And the device should restart by itself
    And the UI should reconnect, and show the version before and after

  @system @firmware-update @refused
  Scenario: Refuse an unsuitable firmware upload
    When I upload a file that isn't ESP32 firmware
    Then the UI should say so, and the device should not restart
    When the mode isn't Off
    Then the UI should say to set it to Off first

  @system @firmware-update @cancel
  Scenario: Cancel firmware upload
    When I select a .bin firmware file
    And I click the "Upload" button
    And I cancel the confirmation dialog
    Then the upload should not proceed

