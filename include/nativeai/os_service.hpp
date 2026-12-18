#pragma once
// OS boundary for the local web service: loopback sockets, child processes,
// own executable path and console stop requests. Implemented per OS in
// src/platform/posix_service.cpp and src/platform/windows_service.cpp.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace nativeai::os {

using SocketHandle = std::intptr_t;
inline constexpr SocketHandle invalid_socket = -1;

// Opens a TCP listener on 127.0.0.1 only. Throws on failure.
// port 0 selects a free port; bound_port() reports it.
SocketHandle listen_loopback(std::uint16_t port);
std::uint16_t bound_port(SocketHandle listener);
// Waits up to timeout_ms for a connection; returns invalid_socket on timeout.
SocketHandle accept_client(SocketHandle listener, int timeout_ms);
// Applies receive and send timeouts to a connected socket.
void set_io_timeout(SocketHandle socket, int timeout_ms);
// Returns bytes read, 0 on orderly close, -1 on error or timeout.
long receive_some(SocketHandle socket, char* buffer, std::size_t size);
bool send_all(SocketHandle socket, const char* data, std::size_t size);
void close_socket(SocketHandle socket);

// Child process with separately captured stdout and stderr, stdin closed.
// The child runs in its own process group (POSIX) or job object (Windows)
// so terminate() also stops processes it started.
class ChildProcess {
public:
    virtual ~ChildProcess() = default;
    // Blocking read; returns bytes read, 0 at end of stream, -1 on error.
    virtual long read_stdout(char* buffer, std::size_t size) = 0;
    virtual long read_stderr(char* buffer, std::size_t size) = 0;
    virtual void terminate() = 0;
    // Waits for exit and returns the exit code (or 1 when unknown).
    virtual int wait() = 0;
};

// Starts executable with argv (args[0] is ignored and replaced by executable).
// No shell is involved. Throws on failure.
std::unique_ptr<ChildProcess> spawn(const std::filesystem::path& executable,
                                    const std::vector<std::string>& args);

std::filesystem::path self_executable();

// Installs Ctrl-C / SIGTERM handling that only sets a flag.
void install_stop_handler();
bool stop_requested();

// Fills buffer with cryptographically secure random bytes. Throws on failure.
void secure_random(unsigned char* buffer, std::size_t size);

// Asks the desktop to open an http://127.0.0.1 URL in the default browser.
// Best effort: returns false if no opener is available (headless systems).
bool open_local_url(const std::string& url);

// Writes a file readable only by the current user (best effort on Windows,
// where the workspace ACL applies). Replaces an existing file.
void write_private_file(const std::filesystem::path& path, const std::string& data);

} // namespace nativeai::os
