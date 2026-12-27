Feature: Dashboard View
  As a user monitoring a kiln firing
  I want to see real-time temperature data and profile status
  So that I can track the firing progress

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected
    And I am on the Dashboard view

  @dashboard @status-bar
  Scenario: Status bar displays current state
    Then the status bar should display:
      | field       | format                      |
      | Kiln temp   | XXX.X°C, in large type      |
      | Target temp | XXX.X°C, only if there is one |
      | State       | such as "Off" or "Running"  |

  @dashboard @stats-cards
  Scenario: Dashboard shows statistics cards
    Then I should see cards for power, case temperature, profile time, and energy

  @dashboard @chart
  Scenario: Temperature chart displays history
    Then the temperature chart should be visible
    And the chart should show the last 24 hours of temperature data
    And the chart should have a "Kiln" line in orange
    And the chart should have a "Target" line in green dashed style
    And the chart should have an "Env" line in gray
    And the chart should have a "Case" line in gray

  @dashboard @chart @real-time
  Scenario: Chart updates in real-time
    Given the chart is displaying temperature history
    When a new temperature update is received via WebSocket
    Then the chart should add the new data point
    And the chart should auto-scroll if auto-scroll is enabled

  @dashboard @chart @zoom
  Scenario: Chart zoom controls
    Given the chart is displaying temperature history
    When I scroll the mouse wheel on the chart
    Then the chart should zoom in or out
    And the overview bar should update to show the current viewport

  @dashboard @chart @pan
  Scenario: Chart pan controls
    Given the chart is displaying temperature history
    When I click and drag on the chart
    Then the chart should pan left or right
    And auto-scroll should be disabled

  @dashboard @chart @reset-zoom
  Scenario: Reset zoom button
    Given the chart has been zoomed in
    When I click the "Reset Zoom" button
    Then the chart should return to the default 1-hour view
    And the current time should be positioned at 67% from the left

  @dashboard @chart @auto-scroll
  Scenario: Auto-scroll toggle
    Given auto-scroll is disabled
    When I click the "Auto Scroll" button
    Then the chart should snap to show current time
    And the button should show a pause icon
    And new data points should cause the chart to scroll

  @dashboard @chart @now-marker
  Scenario: Now marker on chart
    Then the chart should display a vertical "Now" marker
    And the marker should indicate the current time position

  @dashboard @chart @overview-bar
  Scenario: Overview bar navigation
    Given the chart is displaying temperature history
    Then the overview bar should show the current viewport position
    When I click and drag on the overview bar
    Then the main chart should pan to the corresponding position

  @dashboard @chart @profile-line
  Scenario: Profile line overlay when loaded but not started
    Given a profile is loaded but not started
    Then the chart should display the profile line as a cyan dashed line
    And the profile should follow the current time (start at "now")
    And the profile should NOT drift to the left as time passes

  @dashboard @chart @profile-line @start-temp
  Scenario: Profile line starts at the profile's start temperature
    Given the kiln is currently at 75°C
    When I load a profile with a start temperature of 20°C
    Then the profile line should start at 20°C on the chart
    And if the first segment has a ramp time, the profile should slope from 20°C to the first target
    And if the first segment has zero ramp time, the profile should show a vertical jump from 20°C

  @dashboard @chart @profile-line
  Scenario: Profile line anchors when started
    Given a profile is loaded and started
    Then the profile should be anchored to the profile start time
    And the profile should move left as time passes (locked to history)

  @dashboard @chart @profile-line
  Scenario: Profile line resets when new profile loaded
    Given a profile was previously run and stopped
    When I load a different profile
    Then the profile should reset to follow current time
    And the profile should NOT remain anchored to the previous profile's start time

  @dashboard @chart @profile-line
  Scenario: Profile line cleared when unloaded
    Given a profile is loaded
    When I click the "Clear Profile" button
    Then the profile line should be removed from the chart

  @dashboard @chart @profile-line
  Scenario: Profile line restores correctly on page reload while running
    Given a profile is running
    When I reload the page
    Then the profile should be anchored to the original profile start time
    And the profile should NOT reset to follow current time

  @dashboard @chart @profile-line
  Scenario: Profile line restores correctly on page reload after stopped
    Given a profile was run and then stopped
    When I reload the page
    Then the profile should remain anchored to the original profile start time
    And the profile should show where the profile was relative to history

  @dashboard @chart @profile-line
  Scenario: Profile line stays anchored when stopped
    Given a profile is running
    When I stop the profile
    Then the profile should remain anchored to the original start time
    And the profile should NOT reset to follow current time

  @dashboard @chart @profile-line
  Scenario: Profile line re-anchors when restarted
    Given a profile was run and then stopped
    And the profile is anchored to the original start time
    When I start the same profile again (without loading a new one)
    Then the profile should anchor to the NEW start time
    And the profile should NOT remain at the old start time

  @dashboard @fault
  Scenario: Fault banner shows what went wrong
    Given a profile is running
    When the kiln thermocouple fails
    Then the heater should switch off
    And the status badge should show "FAULT"
    And a banner should show the fault code and message
    And the banner should say how to continue

  @dashboard @fault
  Scenario: Fault banner persists on page reload
    Given the furnace is in the Fault state
    When I reload the page
    Then the banner should still show the same fault

  @dashboard @fault
  Scenario: A fault is explained on every page
    Given the furnace is in the Fault state
    When I open any other page
    Then the banner should show the fault, with "Clear Fault"

  @dashboard
  Scenario: Disabled buttons look disabled
    Then every disabled button should be plain grey

  @dashboard @fault
  Scenario: Only Clear Fault clears a fault
    Given the furnace is in the Fault state
    Then Start and Load should be disabled
    And choosing any mode should leave it in the Fault state
    And "Clear Fault" should be refused, with a reason, while the cause is still there
    When the cause is gone and I click "Clear Fault"
    Then the banner should disappear
    And the status badge should show "OFF"

  @dashboard @current
  Scenario: Calibrate the current sensor
    Given the furnace is heating
    And the element current is marked as uncalibrated
    When I enter a clamp meter reading and click "Calibrate"
    Then the element current should match the clamp meter
    And it should no longer be marked as uncalibrated

  @dashboard @controls
  Scenario: Only the controls for the current mode are shown
    Then Off and Profile mode should offer a profile to load
    And Profile mode should offer Start and Clear Profile once one is loaded
    And Manual mode should offer a temperature and Hold Temperature
    And none of these should show while a profile runs

  @dashboard @controls @lid
  Scenario: Stop, the lid, and main power are shown on every page
    Given a profile is loaded
    When I open each page
    Then Stop should be there and enabled
    And the lid should be green with "Lid closed", or orange with "Lid open"
    And "MAIN POWER IS OFF" should show until ON is pressed at the furnace
    And the disabled Start button should say why
    But the lid should be "Lid unknown" while the connection is lost

  @dashboard @progress
  Scenario: Progress through a run
    Given a profile is running
    Then I should see its step, whether it is heating, cooling, or holding, and the time left in that part
    And I should see when it finishes
    When I stop it
    Then I should see the time left instead

  @dashboard @layout
  Scenario: The page fits common screen sizes
    Given a phone, tablet, or desktop screen, upright or sideways
    Then every page should fit its width
    And the temperature, state, lid, and Stop should always be in view
