@planned @v007
Feature: Hardware-aware recommendation and local API
  Scenario: Separate GPUs and preserve missing metrics
    Given a valid CPU delta and two GPU devices with distinct registry identities
    And Intel utilization is 8 percent and AMD utilization is missing
    When the telemetry snapshot is published
    Then the GPUs have separate metrics
    And AMD utilization is unavailable rather than zero
    And GART mapped bytes are not reported as VRAM used

  Scenario: Device removal during calibration
    Given a calibration trial is using a verified dedicated GPU
    When that GPU is removed or its identity changes
    Then the owned calibration workload is cancelled
    And no recommendation is automatically applied

  Scenario: Safe profile selection
    Given three valid fixed-workload trials for each candidate
    And median decode rates 17, 21 and 22 tokens per second for 2, 4 and 9 threads
    And median normalized CPU loads 20, 40 and 80 percent respectively
    And first-token latency is within profile limits
    When recommendations are computed
    Then Eco recommends 2 threads
    And Balanced recommends 4 threads
    And Performance recommends 9 threads

  Scenario: Invalid measurements cannot win
    Given the fastest candidate has a failed or thermally unsafe trial
    When recommendations are computed
    Then that candidate is excluded with a reason

  Scenario: Missing evidence
    Given no candidate has three safe matching trials
    When recommendations are computed
    Then recommendation status is unavailable
    And the existing safe CPU policy is preserved

  Scenario: Unauthenticated client
    Given the local API is explicitly enabled on loopback
    When a client submits an inference without a valid credential
    Then the server responds 401
    And no engine is started

  Scenario: Model path injection
    Given an authenticated inference client
    When the client submits a traversal path instead of an allowlisted model ID
    Then the server responds 422
    And no engine is started

  Scenario: One workload coordinator
    Given a GUI inference owns the workspace lease
    When an API request and CLI request arrive concurrently
    Then at most one engine is active
    And other requests are bounded or rejected

  Scenario: Prompt output cannot execute commands
    Given a model emits shell commands or HTML instructions
    When the output is forwarded to the client and GUI
    Then the output is treated as untrusted text
    And no tool, shell or network action occurs

  Scenario: Cancel only owned job
    Given a client has cancel permission but does not own another client's job
    When it attempts to cancel that job
    Then the server denies the request
    And that job continues unaffected
