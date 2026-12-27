Feature: Words and units
  As a user with a furnace, a kiln, or an oven, who thinks in °C or °F
  I want the page to speak my language
  So that I always know what it means

  @wording @equipment
  Scenario Outline: The page uses the name of my equipment
    Given the equipment type is <type>
    When I open every page, in every state
    Then neither of the other two names should appear
    And the furnace's own messages should use my name too

    Examples:
      | type    |
      | Furnace |
      | Kiln    |
      | Oven    |

  @wording @fault
  Scenario: A fault says what is wrong and what to do
    When a thermocouple fails
    Then I should see its error number, what failed, and how
    And numbered steps for what to do next
    When I press Clear Fault before fixing it
    Then I should see what is still wrong
    When the SSR sticks on instead
    Then I should also be told to switch off at the disconnect now

  @wording @refused
  Scenario: A refused command says what to do instead
    When I give a command that can't be done now
    Then I should see the reason, and which button to press first

  @units
  Scenario: Switch between °C and °F
    When I choose °F beside the temperature
    Then every temperature on every page should be in °F
    And differences should be converted without the 32 degree offset
    And the lines on the chart shouldn't move
    And my choice should still be there after reloading the page

  @units @safety
  Scenario: A temperature typed in °F is never taken as °C
    Given I have chosen °F
    When I hold 1500
    Then the furnace's target should be 815.6°C
    When I hold a temperature above the limit
    Then I should see the limits in °F

  @units
  Scenario: A profile keeps its own unit
    Given I have chosen °F
    When I create a profile
    Then it should start in °F
    When I edit a profile saved in °C
    Then its numbers should be in °C, while the furnace's temperature stays in °F
