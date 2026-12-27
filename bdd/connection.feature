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
    And a banner on every page should say so, with the time of the last reading

  @connection @reconnect
  Scenario: Manual reconnect after disconnect
    Given the WebSocket is disconnected manually
    When I click the Connect button
    Then the connection indicator should show "Connected"
    And the status bar should display current temperatures
    And the chart should reload history data
    And the banner should be hidden

  @connection @auto-reconnect
  Scenario: Automatic reconnection after server disconnect
    Given the WebSocket is connected
    When the server closes the connection unexpectedly
    Then the connection indicator should show "Reconnecting..."
    And the status bar should show "N/A" for all temperatures
    And a banner on every page should say so, with the time of the last reading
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

  @connection @safety
  Scenario: Old readings never look live
    Given the furnace is in the Fault state
    When the connection is lost
    Then the connection banner should show in place of the fault, on every page
    And it should say to press OFF at the furnace to stop it now
    And the dashboard should keep the last readings, greyed
    And every control except Stop, Connect, and Disconnect should be disabled
    When the connection returns
    Then the fault should show again

  @connection @safety
  Scenario: Stop pressed while the connection is lost
    Given a profile is running and the connection is lost
    When I click the "Stop" button
    Then the banner should say the furnace has NOT stopped yet, with "Cancel Stop"
    And cancelling should leave the profile running after the connection returns
    When I disconnect and then click the "Stop" button
    Then the page should connect by itself and stop the profile
    And a banner should say when Stop was pressed and when it reached the furnace, until I dismiss it

  @connection @safety
  Scenario: A Stop lost on the way is sent again
    Given a profile is running
    When the connection fails without the page knowing, and I click the "Stop" button
    Then the banner should say the furnace has NOT stopped yet
    When the connection returns
    Then the profile should stop

  @connection @safety
  Scenario: Stop is repeated until the furnace confirms it
    Given a profile is running
    When I click the "Stop" button and the furnace doesn't confirm it
    Then the page should say so and send it again every 2 seconds
    And the message should go once the furnace confirms it

  @connection @auto-reconnect @success
  Scenario: Successful auto-reconnect
    Given the WebSocket is attempting to reconnect
    When the server becomes available
    Then the connection indicator should show "Connected"
    And the chart should reload history data from the server
    And the loaded profile line should be restored if one was loaded
    And the status bar should display current temperatures

  @connection @recovery
  Scenario: Recover a run after a power cut
    Given a profile is running
    When the power is cut and comes back
    Then the status badge should show "OFF"
    And the UI should say a run was interrupted, with its step and the kiln temperature
    And nothing should heat until someone presses ON at the furnace, chooses Profile, and clicks "Start"
    And the profile should then continue from its saved place

  @connection @disconnect-during-reconnect
  Scenario: Cancel auto-reconnect by clicking Disconnect
    Given the WebSocket is attempting to reconnect
    When I click the Disconnect button
    Then the connection indicator should show "Disconnected"
    And auto-reconnect attempts should stop
    And the Connect button should be enabled

  @connection @address
  Scenario: Connect to a furnace at another address
    Given the page came from one furnace
    When I click the connection indicator
    And I enter another furnace's name or IP address, and click "Save and Connect"
    Then the page should connect to that furnace
    And nothing from the first furnace should still be shown
    And this browser should use that address the next time the page opens
    And "Use This Page's Address" should go back to the first furnace

  @connection @address
  Scenario: A mistyped address is refused
    When I enter an address that is empty or can't be right
    Then I should see an example of a correct one
    And the page should stay connected to the same furnace

  @connection @address @stop
  Scenario: A waiting Stop can't be sent to another furnace
    Given I pressed Stop while the connection was lost
    When I try to change the furnace's address
    Then the change should be refused until the Stop is delivered or cancelled
