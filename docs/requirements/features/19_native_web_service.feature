@implemented @v007
Feature: Native local web service on Windows, Linux and macOS
  The same HTML/CSS/JS interface is served by the C++ core, without Python,
  Docker, a JVM or a browser framework. Loopback only, single owner.

  Scenario: Start the browser UI from a source checkout or portable package
    Given a built or packaged NativeAI with ui/index.html and ui/web-bridge.js next to bin/
    When the user runs "./run.sh web" on macOS or Linux, or "run.cmd gui" on Windows
    Then the service listens on 127.0.0.1 only
    And the default browser opens the UI
    And a fresh random API token is written to SETTINGS/api-token readable only by the user

  Scenario: Reject foreign hosts, origins and unauthenticated calls
    Given the service is running on port P
    When a request arrives with a Host other than 127.0.0.1:P or localhost:P
    Or with a foreign Origin or a cross-site Sec-Fetch-Site
    Then it is rejected with 403
    And API calls without the cookie or bearer token are rejected with 401
    And state-changing calls with only the cookie must come from the page origin

  Scenario: Single-flight inference with cancellation
    Given an inference job is running
    When another inference or a reserve change is submitted
    Then it is rejected with 409
    When the user cancels the job
    Then the child process group or job object is terminated and the job reports "cancelled"

  Scenario: Shutdown leaves no orphaned processes
    Given an inference job is running
    When the user presses Ctrl-C
    Then running jobs are cancelled, the token file is removed and the service exits
