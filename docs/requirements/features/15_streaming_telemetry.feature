@P0 @OPS
Feature: Streaming response and live resource monitoring
  Scenario: Separate output and diagnostics
    Given a trusted local inference engine emits output and diagnostic messages
    When NativeAI reads the subprocess pipes
    Then answer chunks are displayed separately from technical logs
    And split UTF-8 characters are decoded across chunk boundaries
    And each stream is bounded

  Scenario: Monitor while inference is running
    Given an inference subprocess is running in the desktop app
    When the live telemetry timer fires
    Then a separate resource sample is requested without GPU rediscovery
    And the application shows its additional memory budget
    And resource observation does not terminate third-party apps

  Scenario: User changes resource reserve
    Given the user has a valid workspace
    When the user requests a RAM reserve between 25 and 90 percent
    Then the setting is atomically saved
    And later admission estimates use the updated policy

  Scenario: User requests excessive CPU worker count
    Given the policy recommends nine CPU workers
    When the user requests twelve inference threads
    Then the CLI denies that request before starting the engine

  Scenario: User exports the generated answer
    Given a generated answer is displayed
    When the user selects Save answer
    Then a native file chooser opens in the OUT directory by default
    And the application saves only after the user confirms
