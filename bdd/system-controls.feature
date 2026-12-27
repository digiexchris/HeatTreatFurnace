Feature: System Controls
  As a user managing the kiln controller
  I want access to system-level controls
  So that I can manage the connection, and stop the furnace from a script

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected

  @system @connect
  Scenario: Connect button when disconnected
    Given the WebSocket is disconnected
    Then the Connect button should be enabled
    When I click the Connect button
    Then a WebSocket connection should be established
    And the connection indicator should show "Connected"

  @system @connect @disabled
  Scenario: Connect button disabled when connected
    Given the WebSocket is connected
    Then the Connect button should be disabled

  @system @disconnect
  Scenario: Disconnect button when connected
    Given the WebSocket is connected
    Then the Disconnect button should be enabled
    When I click the Disconnect button
    Then the WebSocket connection should be closed
    And the connection indicator should show "Disconnected"
    And auto-reconnect should not be attempted

  @system @disconnect @disabled
  Scenario: Disconnect button disabled when disconnected
    Given the WebSocket is disconnected manually
    Then the Disconnect button should be disabled

  @system @http @stop
  Scenario: Stop over HTTP
    Given a profile is running
    When a script sends POST /api/stop
    Then the profile should stop

  @system @http @security
  Scenario: Other websites can't control the furnace
    When a page on another website sends a POST to the furnace
    Then the furnace should refuse it
