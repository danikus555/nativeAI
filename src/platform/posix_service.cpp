// POSIX (Linux, macOS) implementation of the local service OS boundary.
#include "nativeai/os_service.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <atomic>
#include <fstream>
#include <spawn.h>
#include <thread>
#include <unistd.h>
extern char** environ;
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace nativeai::os {
namespace fs = std::filesystem;
namespace {

std::atomic<bool> g_stop{false};

void on_signal(int) { g_stop.store(true); }

int fd_of(SocketHandle s) { return static_cast<int>(s); }

class PosixChild final : public ChildProcess {
public:
    PosixChild(pid_t pid, int out, int err) : pid_(pid), out_(out), err_(err) {}
    PosixChild(const PosixChild&) = delete;
    PosixChild& operator=(const PosixChild&) = delete;
    ~PosixChild() override {
        terminate();
        wait();
        if (out_ >= 0) ::close(out_);
        if (err_ >= 0) ::close(err_);
    }
    long read_stdout(char* b, std::size_t n) override { return read_fd(out_, b, n); }
    long read_stderr(char* b, std::size_t n) override { return read_fd(err_, b, n); }
    void terminate() override {
        if (!reaped_.load()) ::kill(-pid_, SIGKILL); // whole process group
    }
    int wait() override {
        if (reaped_.load()) return code_;
        int status = 0;
        pid_t r;
        do { r = ::waitpid(pid_, &status, 0); } while (r < 0 && errno == EINTR);
        code_ = (r == pid_ && WIFEXITED(status)) ? WEXITSTATUS(status) : 1;
        reaped_.store(true);
        return code_;
    }

private:
    static long read_fd(int fd, char* b, std::size_t n) {
        for (;;) {
            ssize_t r = ::read(fd, b, n);
            if (r >= 0) return static_cast<long>(r);
            if (errno != EINTR) return -1;
        }
    }
    pid_t pid_;
    int out_;
    int err_;
    std::atomic<bool> reaped_{false};
    int code_ = 1;
};

} // namespace

SocketHandle listen_loopback(std::uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) throw std::runtime_error("socket creation failed");
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    int yes = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(fd, 16) != 0) {
        ::close(fd);
        throw std::runtime_error("cannot listen on 127.0.0.1; is the port already in use?");
    }
    return fd;
}

std::uint16_t bound_port(SocketHandle listener) {
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    if (::getsockname(fd_of(listener), reinterpret_cast<sockaddr*>(&addr), &len) != 0) return 0;
    return ntohs(addr.sin_port);
}

SocketHandle accept_client(SocketHandle listener, int timeout_ms) {
    pollfd p{fd_of(listener), POLLIN, 0};
    if (::poll(&p, 1, timeout_ms) <= 0) return invalid_socket;
    int fd = ::accept(fd_of(listener), nullptr, nullptr);
    if (fd < 0) return invalid_socket;
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    int yes = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));
#endif
    return fd;
}

void set_io_timeout(SocketHandle s, int timeout_ms) {
    timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
    ::setsockopt(fd_of(s), SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(fd_of(s), SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

long receive_some(SocketHandle s, char* buffer, std::size_t size) {
    for (;;) {
        ssize_t r = ::recv(fd_of(s), buffer, size, 0);
        if (r >= 0) return static_cast<long>(r);
        if (errno != EINTR) return -1;
    }
}

bool send_all(SocketHandle s, const char* data, std::size_t size) {
#ifdef MSG_NOSIGNAL
    constexpr int flags = MSG_NOSIGNAL;
#else
    constexpr int flags = 0;
#endif
    while (size) {
        ssize_t r = ::send(fd_of(s), data, size, flags);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        data += r;
        size -= static_cast<std::size_t>(r);
    }
    return true;
}

void close_socket(SocketHandle s) {
    if (s != invalid_socket) ::close(fd_of(s));
}

std::unique_ptr<ChildProcess> spawn(const fs::path& executable, const std::vector<std::string>& args) {
    int out[2], err[2];
    if (::pipe(out) != 0) throw std::runtime_error("pipe failed");
    if (::pipe(err) != 0) { ::close(out[0]); ::close(out[1]); throw std::runtime_error("pipe failed"); }
    for (int fd : {out[0], err[0]}) ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    std::vector<std::string> owned = args;
    if (owned.empty()) owned.emplace_back();
    owned[0] = executable.string();
    std::vector<char*> argv;
    for (auto& a : owned) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t pid = ::fork();
    if (pid < 0) {
        for (int fd : {out[0], out[1], err[0], err[1]}) ::close(fd);
        throw std::runtime_error("fork failed");
    }
    if (pid == 0) {
        // Child: only async-signal-safe calls until exec.
        ::setpgid(0, 0);
        int devnull = ::open("/dev/null", O_RDONLY);
        if (devnull >= 0) { ::dup2(devnull, 0); ::close(devnull); }
        ::dup2(out[1], 1);
        ::dup2(err[1], 2);
        ::close(out[1]);
        ::close(err[1]);
        ::signal(SIGPIPE, SIG_DFL);
        ::signal(SIGINT, SIG_DFL);
        ::signal(SIGTERM, SIG_DFL);
        ::execv(argv[0], argv.data());
        ::_exit(127);
    }
    ::setpgid(pid, pid); // also set from the parent to avoid a race with terminate()
    ::close(out[1]);
    ::close(err[1]);
    return std::make_unique<PosixChild>(pid, out[0], err[0]);
}

fs::path self_executable() {
#ifdef __APPLE__
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) != 0) throw std::runtime_error("cannot locate executable");
    return fs::canonical(buf.c_str());
#else
    return fs::canonical("/proc/self/exe");
#endif
}

void install_stop_handler() {
    struct sigaction sa{};
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    ::sigaction(SIGINT, &sa, nullptr);
    ::sigaction(SIGTERM, &sa, nullptr);
    ::signal(SIGPIPE, SIG_IGN);
}

bool stop_requested() { return g_stop.load(); }

void secure_random(unsigned char* buffer, std::size_t size) {
    std::ifstream in("/dev/urandom", std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(buffer), static_cast<std::streamsize>(size)))
        throw std::runtime_error("secure random source unavailable");
}

bool open_local_url(const std::string& url) {
    if (url.rfind("http://127.0.0.1:", 0) != 0) return false;
#ifdef __APPLE__
    const char* opener = "/usr/bin/open";
#else
    const char* opener = "xdg-open";
#endif
    std::string a0 = opener, a1 = url;
    char* argv[] = {a0.data(), a1.data(), nullptr};
    pid_t pid = 0;
    if (::posix_spawnp(&pid, opener, nullptr, nullptr, argv, environ) != 0) return false;
    std::thread([pid] { int status = 0; while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {} }).detach();
    return true;
}

void write_private_file(const fs::path& path, const std::string& data) {
    auto tmp = path;
    tmp += ".tmp-" + std::to_string(::getpid());
    int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, S_IRUSR | S_IWUSR);
    if (fd < 0) throw std::runtime_error("cannot create private file");
    bool ok = ::fchmod(fd, S_IRUSR | S_IWUSR) == 0;
    const char* p = data.data();
    std::size_t left = data.size();
    while (ok && left) {
        ssize_t w = ::write(fd, p, left);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) { ok = false; break; }
        p += w;
        left -= static_cast<std::size_t>(w);
    }
    if (::close(fd) != 0) ok = false;
    if (ok) ok = ::rename(tmp.c_str(), path.c_str()) == 0;
    if (!ok) { ::unlink(tmp.c_str()); throw std::runtime_error("cannot write private file"); }
}

} // namespace nativeai::os
