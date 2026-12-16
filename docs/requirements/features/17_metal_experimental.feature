Feature: Experimental dedicated Metal GPU execution

  Scenario: Preserve stable CPU mode
    Given a working CPU engine
    When the user explicitly builds the experimental Metal engine
    Then CPU source and binary are not modified
    And CPU is still the default for inference

  Scenario: Conservative GPU admission
    Given an eligible dedicated Metal GPU with registry ID and a recommended working set
    And a model whose full estimate fits the GPU and host planning ceilings
    When the user requests seven GPU layers with a fixed seed
    Then the core passes the selected GPU registry ID and layer count to the separate engine
    And the reported GPU ceiling leaves at least 25 percent of the known limit unused
    And the engine diagnostics are used to report actual offloaded layers

  Scenario: Reject unavailable or unsafe GPU configurations
    Given the Metal engine is missing or the eligible dedicated device is absent or the GPU budget is exceeded or thermal state is serious
    When the user checks Metal requirements
    Then the GPU request is denied
    And the CPU mode remains available subject to host admission policy

  Scenario: Render untrusted answer text safely
    Given a generated response containing Markdown and HTML-like text
    When the GUI renders the final response
    Then supported Markdown is formatted with text-only DOM nodes
    And no generated HTML or script is executed
