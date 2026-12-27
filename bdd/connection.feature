Feature: WebSocket Connection Management
  As a user of the HeatTreatFurnace interface
  I want to see the connection status and control the connection
  So that I know when the kiln is reachable and can reconnect if needed

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the simulator backend is running

  @connection @status-bar
  Scenario: Initial connection on page load
    When the page finishes loading
    Then the connection indicator should show "Connected"
    And the status bar should display current temperatures
    And the Connect button should be disabled
    And the Disconnect button should be enabled

  @connection @disconnect
  Scenario: Manual disconnect
    Given the WebSocket is connected
    When I click the Disconnect button
    Then the connection indicator should show "Disconnected"
    And the status bar should show "N/A" for all temperatures
    And the status badge should show "OFFLINE"
    And the Connect button should be enabled
    And the Disconnect button should be disabled
    And the chart should display "CONNECTION LOST" overlay

  @connection @reconnect
  Scenario: Manual reconnect after disconnect
    Given the WebSocket is disconnected manually
    When I click the Connect button
    Then the connection indicator should show "Connected"
    And the status bar should display current temperatures
    And the chart should reload history data
    And the "CONNECTION LOST" overlay should be hidden

  @connection @auto-reconnect
  Scenario: Automatic reconnection after server disconnect
    Given the WebSocket is connected
    When the server closes the connection unexpectedly
    Then the connection indicator should show "Reconnecting..."
    And the status bar should show "N/A" for all temperatures
    And the chart should display "CONNECTION LOST" overlay
    And the Disconnect button should be enabled
    And the Connect button should be disabled

  @connection @auto-reconnect
  Scenario: Keep reconnecting however long it takes
    Given the WebSocket is attempting to reconnect
    When the server remains unavailable for several minutes
    Then the connection indicator should still show "Reconnecting..."
    And the UI should try again every 3 seconds

  @connection @auto-reconnect @silent
  Scenario: The furnace goes silent without closing the connection
    Given the WebSocket is connected
    When nothing arrives from the server for 10 seconds
    Then the connection indicator should show "Reconnecting..."
    And the status bar should show "N/A" for all temperatures

  @connection @auto-reconnect @success
  Scenario: Successful auto-reconnect
    Given the WebSocket is attempting to reconnect
    When the server becomes available
    Then the connection indicator should show "Connected"
    And the chart should reload history data from the server
    And the loaded program profile should be restored if one was loaded
    And the status bar should display current temperatures

  @connection @recovery
  Scenario: Recover a run after a power cut
    Given a program is running
    When the power is cut and comes back
    Then the status badge should show "OFF"
    And the UI should say a run was interrupted, with its step and the kiln temperature
    And nothing should heat until someone presses ON at the furnace, chooses Profile, and clicks "Start"
    And the program should then continue from its saved place

  @connection @disconnect-during-reconnect
  Scenario: Cancel auto-reconnect by clicking Disconnect
    Given the WebSocket is attempting to reconnect
    When I click the Disconnect button
    Then the connection indicator should show "Disconnected"
    And auto-reconnect attempts should stop
    And the Connect button should be enabled
