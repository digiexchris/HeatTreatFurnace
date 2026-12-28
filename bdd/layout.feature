Feature: Any screen, and anyone
  As a user with a phone, a tablet, or a computer
  I want every page to suit my screen, my eyes, and my hands
  So that I can always see the temperature and stop the heat

  @layout
  Scenario: Every page fits every screen
    Given a phone, tablet, laptop, or desktop screen, upright or sideways
    When I open every page, in every state
    Then nothing should run off the side, overlap, or be cut off
    And the temperature, state, lid, and Stop should be in view without scrolling
    And every control should be at least 44 pixels high and wide

  @layout @accessibility
  Scenario: Everything can be read and used by everyone
    Given my device is set to light or dark
    When I open every page, in every state
    Then text should have enough contrast
    And every control should have a name for screen readers
    And nothing should be told apart by its colour alone

  @layout @theme
  Scenario: The charts follow the light or dark setting
    When I change my device from dark to light
    Then the page and its charts should change without reloading

  @layout @phone
  Scenario: The other pages are under More on a phone
    Given a phone
    Then the menu should have Dashboard, Profiles, Logs, and More
    And Preferences, System, and About should be under More

  @layout @phone
  Scenario: The chart fills a phone held sideways
    When I turn my phone sideways
    Then the chart should fill the screen
    And the temperatures and Stop should be in a strip beside it
