Feature: Time Without Internet
  As a user whose furnace may have no internet
  I want its history and logs to be complete and in order
  So that I can rely on them wherever the furnace is

  Background:
    Given the furnace has no battery, so it forgets the time when it restarts

  @time
  Scenario: The time comes from the internet, or else from a browser
    Given the furnace has no internet
    When I open the page
    Then the furnace should take the time from my browser
    When the internet connects
    Then the furnace should use its time instead
    And another browser should never replace that

  @time
  Scenario: Nothing is lost when the furnace never knows the time
    Given nothing has told the furnace the time
    When a run is interrupted by a power cut and resumed
    Then the history should stay on the chart
    And the log should be listed with "Date unknown"
    And its chart should count from the start, and mark the restart with "Restarted, time off unknown"

  @time
  Scenario: A browser that connects later dates what was already recorded
    Given a run was recorded before anything told the furnace the time
    When a browser that knows the time connects
    Then the log should show when the run started

  @time
  Scenario: Browsers whose clocks disagree
    Given one browser's clock is a day fast
    When it connects before mine
    Then the newest reading should line up with now in both browsers
    And the log of a run in progress should start today in both
