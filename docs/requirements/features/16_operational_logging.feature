Feature: Daily operational logging and clean model output

  Scenario: Separate routine actions and failures
    Given a valid workspace with no errors recorded today
    When NativeAI starts and samples resources
    Then activity events are appended to LOGS/ACTIVITY/YYYY/MMYYYY/DDMMYYYY.log
    And no daily error file exists
    When a core command fails after workspace resolution
    Then an error event is appended to LOGS/ERROR/YYYY/MMYYYY/DDMMYYYY.log

  Scenario: Rotate days across month and year boundaries
    Given one or more previous-day log files
    When NativeAI starts or records an event on a later local calendar date
    Then each previous-day file is compressed to the same filename plus .gz
    And the original is removed only after successful archive publication
    And the current day's log is in its own year and month-year directory
    And no archive is automatically deleted

  Scenario: Preserve data if rotation cannot complete
    Given a previous-day log and an existing archive at its destination
    When rotation is attempted
    Then the existing archive is not replaced
    And the original log is preserved
    And rotation reports an incomplete status

  Scenario: Keep conversations out of automatic logs
    Given a GUI inference request containing private text
    When the request completes
    Then the automatic logs contain correlated event IDs and numerical performance metadata if available
    And no prompt, generated text, raw diagnostics or model filename is persisted automatically

  Scenario: Suppress engine end markers
    Given a model response containing the engine end-of-text marker
    When the response is streamed in multiple chunks
    Then the GUI displays the answer without the marker
    And saving the answer writes the cleaned text
