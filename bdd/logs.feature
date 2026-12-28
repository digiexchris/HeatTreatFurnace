Feature: Logs Page
  As a user reviewing firing history
  I want to view and download log files
  So that I can analyze past firings

  Background:
    Given the HeatTreatFurnace frontend is loaded in a browser
    And the WebSocket is connected
    And I am on the Logs view

  @logs @list
  Scenario: View list of log files
    Then I should see a table of log files
    And each log row should show:
      | column  | description                                      |
      | Name    | Log filename (number_profile), newest first      |
      | Started | Date and time, or "Date unknown" if it isn't known |
      | Size    | File size                                        |
    And each log row should have View Chart and Download buttons

  @logs @view
  Scenario: View a run as a chart
    When I click the "View Chart" button for a log file
    Then I should see the planned and actual temperature, and the power below them
    And I should see the result, run time, highest temperature, and energy
    And each event should be numbered on the chart and listed with its time
    And the time spent catching up should be shaded and listed

  @logs @view
  Scenario: Every way that a run can end
    Then a run that finished should say "Completed"
    And a run that was stopped should say "Stopped"
    And a run that a fault stopped should say the fault's code
    And a run that a power cut stopped should say "Cut off"
    And a run in progress should say "Running"

  @logs @view
  Scenario: A log that can't be shown
    Given a log file is damaged
    When I click its "View Chart" button
    Then the page should say so, and still let me download it

  @logs @download
  Scenario: Download a log file
    When I click the "Download" button for a log file
    Then the browser should download the log file
    And the file should be in CSV format, with its times in UTC
    And its name should include the date, if it's known

  @logs @empty
  Scenario: No logs available
    Given there are no log files on the server
    Then I should see a message indicating no logs are available

