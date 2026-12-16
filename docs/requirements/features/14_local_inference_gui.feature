@P0 @MDL
Feature: Local model admission and desktop interface
  Scenario: Inspect supported model metadata
    Given a trusted little-endian GGUF model in IN/MODELS
    When the user requests model requirements
    Then the runtime reads bounded metadata
    And estimates memory for a supported architecture
    And compares it against the current advisory budget

  Scenario: Insufficient model memory
    Given a model memory estimate above the current resource budget
    When the user requests inference
    Then the external inference engine is not started
    And the runtime advises closing unused applications

  Scenario: Native macOS window
    Given the NativeAI CLI has been compiled on macOS
    When the user runs the GUI launcher
    Then a native window displays local hardware diagnostics
    And the user can choose a workspace and list local models
    And arbitrary shell commands are not accepted from the UI

  Scenario: Single local inference task
    Given an explicitly installed trusted compatible CPU inference engine
    And a trusted supported GGUF model with adequate estimated resources
    When the user submits a prompt
    Then the adapter starts the engine with a bounded context and token limit
    And GPU offload is disabled
    And the result is displayed in the window after execution

  Scenario: Stop local task
    Given the application owns an active inference subprocess
    When the user requests Stop
    Then only the owned subprocess is terminated
    And no unrelated application is terminated

  Scenario: Low workspace disk space
    Given the workspace filesystem has 10 percent available space
    When the controller reports diagnostics
    Then a low disk space advisory is displayed
    And disk space is never counted as RAM
