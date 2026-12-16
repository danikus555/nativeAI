@RES @P0
Feature: Resource advisory and bounded monitoring
  Scenario: Requested memory exceeds advisory budget
    Given the resource manager has a known memory budget of 7065 MiB
    When the caller checks a request of 10240 MiB
    Then the admission estimate is denied
    And the CLI exits with status 2
    And the user is advised to close unused applications
    And no memory is allocated for the request
    And no third party application is terminated

  Scenario: Memory telemetry is missing
    Given the resource manager cannot estimate available memory
    When the caller checks a requested memory budget
    Then the resource state is UNKNOWN
    And the admission estimate is denied

  Scenario: Recover from high resource pressure
    Given the watch command has observed CRITICAL resource pressure
    When three consecutive lower severity samples are observed
    Then the resource state may recover
    And a new high severity sample escalates immediately

  Scenario: Separate shared GPU memory from physical capacity
    Given an integrated GPU reports shared system memory
    Then the reported working set is not added to physical RAM
    And a Metal working set recommendation is not reported as physical VRAM
