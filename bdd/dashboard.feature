Feature: Dashboard View
  As a user monitoring a furnace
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
      | Furnace temp | XXX.X°C, in large type      |
      | Target temp | XXX.X°C, only if there is one |
      | State       | such as "Off" or "Running"  |

  @dashboard @stats-cards
  Scenario: Dashboard shows statistics cards
    Then I should see cards for power, case temperature, profile time, run time, energy, and the profile's last run
    And in Manual mode, I should see power, case temperature, time held, and energy

  @dashboard @stats-cards @energy
  Scenario: Power in kW and energy need a line voltage and a calibrated current sensor
    Given no line voltage has been entered
    Then the power card should show only a percentage
    And the energy card should say "Enter your line voltage to track energy." with a link to Preferences
    When I enter the line voltage
    Then the energy card should ask me to calibrate the current sensor
    When I calibrate it while the furnace is heating
    Then the power card should also show kW
    And the energy card should show kWh, what it covers, and since when

  @dashboard @stats-cards @last-run
  Scenario: The last run of a profile is shown once it's over
    Given a profile that has never been run
    Then the last run card should say "Not run yet"
    When I run it, stop it before the end, and clear it
    Then the last run card and the Profiles page should show how long it took and when it was
    And after I edit the profile, they should say "before the last edit"

  @dashboard @stats-cards @last-run
  Scenario: Run time keeps counting while the furnace catches up
    Given a profile is running
    When the profile waits for the furnace
    Then the run time should be longer than the profile time
    And it should say how much of it was catching up

  @dashboard @chart
  Scenario: Temperature chart displays history
    Then the temperature chart should be visible
    And the chart should show up to the last 24 hours of temperature data
    And a legend under the chart should show each line's colour and style:
      | line     | style                                              |
      | Furnace  | solid                                              |
      | Target   | dashed, named "Profile" while a profile is loaded  |
      | Case     | dotted, on its own scale on the right              |
    And a strip under the temperatures should show the average heating power

  @dashboard @chart
  Scenario: The history stays on the chart in every mode
    Given a profile has been run and stopped
    When I change the mode to Off, then to Manual
    Then the temperature history should stay on the chart
    And only the profile's line should go away

  @dashboard @chart @tooltip
  Scenario: A tooltip follows the mouse on the chart
    When I move the mouse over the chart
    Then a tooltip should show the time and the furnace, case, and power at that time
    And with a profile loaded, it should show how far into the profile that is and its temperature
    And it should still follow the mouse after a click

  @dashboard @chart @catch-up
  Scenario: The chart shows where the furnace was catching up
    Given a profile is running
    When the profile waits for the furnace to get close to its target
    Then that part of the furnace's line should be solid purple over a shaded band
    And the legend should include "Catching Up To Profile"
    And the profile's line should be level there, with the rest of it moved later

  @dashboard @chart @real-time
  Scenario: Chart updates in real-time
    Given the chart is displaying temperature history
    When a new temperature update is received via WebSocket
    Then the chart should add the new data point
    And the chart should auto-scroll if auto-scroll is enabled

  @dashboard @chart @zoom
  Scenario: Chart zoom controls
    Given the chart is displaying temperature history
    When I scroll the mouse wheel on the chart, or drag across part of it
    Then the chart should zoom in or out around the mouse, or to the part I dragged across
    And it should stay there when new readings arrive
    And the overview bar should update to show the current viewport

  @dashboard @chart @pan
  Scenario: Chart pan controls
    Given the chart is displaying temperature history
    When I drag a finger across the chart
    Then the chart should pan left or right
    And auto-scroll should be disabled

  @dashboard @chart @pan
  Scenario: Move along the chart at the same zoom
    Given the chart has been zoomed in
    When I press the arrow buttons, scroll sideways, or hold Shift and scroll
    Then the chart should move earlier or later at the same zoom
    And it should stop at the ends of the history and the profile
    And it should stay there when new readings arrive

  @dashboard @chart @reset-zoom
  Scenario: Reset zoom button
    Given the chart has been zoomed in
    When I click the "Reset Zoom" button
    Then the chart should show the whole profile
    And without a profile, it should show 1 hour, with the current time 67% from the left
    And the chart should follow the current time again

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
  Scenario: Profile line before a run
    Given a profile is loaded but not started
    Then the chart should show the whole profile as a blue dashed line
    And its start point should be at the current time

  @dashboard @chart @profile-line @start-temp
  Scenario: Profile line starts at the profile's start temperature
    Given the furnace is currently at 75°C
    When I load a profile with a start temperature of 20°C
    Then the profile line should start at 20°C on the chart
    And if the first segment has a ramp time, the profile should slope from 20°C to the first target
    And if the first segment has zero ramp time, the profile should show a vertical jump from 20°C

  @dashboard @chart @profile-line
  Scenario: Profile line during a run
    Given a profile is running
    Then the part already run should stay where it was in the history
    And the rest should begin at the current time
    And reloading the page should show the same line

  @dashboard @chart @profile-line
  Scenario: Profile line while a run is stopped or paused
    Given a profile is running
    When I stop it, or open the lid
    Then the profile's line should be level from there to the current time
    And the rest should begin at the current time

  @dashboard @chart @profile-line
  Scenario: Profile line cleared when unloaded
    Given a profile is loaded
    When I click the "Clear Profile" button
    Then the profile line should be removed from the chart

  @dashboard @start-point
  Scenario: The start point is shown beside Start
    Given a profile is loaded
    Then the page should show where the profile starts
    And how far the furnace must first heat or cool, what is skipped or repeated, and how much is left
    And after a stop, the start point should be where the run stopped

  @dashboard @start-point
  Scenario: Choose a start point on the chart
    Given a profile is loaded
    When I click a point on the chart
    Then a small box should open with Cancel under the mouse, above "Jump to Here"
    And it should say what jumping there means
    And its buttons should ignore clicks for the first half second
    When I click "Jump to Here"
    Then the profile should start from that point
    And nothing should heat until I press Start

  @dashboard @start-point @touch
  Scenario: Choose a start point by tapping
    Given a profile is loaded, on a phone
    When I tap a point on the chart
    Then the same box should open, and fit on the screen
    When the connection is lost
    Then the box should close

  @dashboard @start-point
  Scenario: Jump during a run
    Given a profile is running
    When I click a point on the chart and click "Jump to Here"
    Then the run should go there at once and keep running

  @dashboard @start-point
  Scenario: Choose a start point from a list
    Given a profile was stopped
    When I click "Jump to Another Point"
    Then I can choose where it stopped, the beginning, or where the profile reaches a temperature
    And every time it reaches that temperature should be listed, marked "while heating" or "while cooling"
    And choosing one should open the same box on the chart

  @dashboard @start-point @keyboard
  Scenario: Choose a start point with the keyboard
    Given a profile is loaded
    When I move to the chart and press the arrow keys
    Then the tooltip should move through the profile
    When I press Enter
    Then the same box should open, with Cancel selected
    And Escape should close it

  @dashboard @fault
  Scenario: Fault banner shows what went wrong
    Given a profile is running
    When the furnace thermocouple fails
    Then the heater should switch off
    And the status badge should show "Fault" and its code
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
    When I enter a clamp meter reading and click "Calibrate Current Sensor"
    Then the element current should match the clamp meter
    And it should no longer be marked as uncalibrated

  @dashboard @current-sensor
  Scenario: New elements are learned again
    Given the current sensor is calibrated
    When I click "Clear Saved Element Current Curve" in Preferences and confirm
    Then the sensor should stay calibrated
    And the energy card should show "Calibrating..." while it learns the new elements' current
    And then show kWh again, with nothing lost from the total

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

  @dashboard @tab
  Scenario: See the state while another tab is in front
    Given a profile is running at 512°C
    Then the browser tab's title should be "512°C RUNNING"
    When the connection is lost
    Then the browser tab's title should be "NO CONNECTION"
