// Windows implementation of the local service OS boundary (Winsock, Win32 processes, job objects).
#include "nativeai/os_service.hpp"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>

#include <atomic>
#include <limits>
#include <stdexcept>

namespace nativeai::os {
namespace fs = std::filesystem;
namespace {

std::atomic<bool> g_stop{false};

BOOL WINAPI on_console(DWORD) {
    g_stop.store(true);
    return TRUE;
}

struct WinsockInit {
    WinsockInit() {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) throw std::runtime_error("Winsock initialization failed");
    }
    ~WinsockInit() { WSACleanup(); }
};

void ensure_winsock() { static WinsockInit init; }

SOCKET sock(SocketHandle s) { return static_cast<SOCKET>(s); }

std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) throw std::runtime_error("invalid UTF-8 argument");
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// CommandLineToArgvW-compatible quoting.
std::wstring quote(const std::wstring& s) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : s) {
        if (c == L'\\') { ++slashes; continue; }
        if (c == L'"') out.append(slashes * 2 + 1, L'\\');
        else out.append(slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, L'\\');
    return out + L'"';
}

class Handle {
public:
    explicit Handle(HANDLE h = nullptr) : h_(h) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { reset(); }
    HANDLE get() const { return h_; }
    void reset(HANDLE h = nullptr) {
        if (h_ && h_ != INVALID_HANDLE_VALUE) CloseHandle(h_);
        h_ = h;
    }
    HANDLE release() { HANDLE h = h_; h_ = nullptr; return h; }

private:
    HANDLE h_;
};

class WindowsChild final : public ChildProcess {
public:
    WindowsChild(HANDLE process, HANDLE job, HANDLE out, HANDLE err)
        : process_(process), job_(job), out_(out), err_(err) {}
    ~WindowsChild() override {
        terminate();
        wait();
    }
    long read_stdout(char* b, std::size_t n) override { return read_pipe(out_.get(), b, n); }
    long read_stderr(char* b, std::size_t n) override { return read_pipe(err_.get(), b, n); }
    void terminate() override { TerminateJobObject(job_.get(), 1); }
    int wait() override {
        DWORD code = 1;
        if (WaitForSingleObject(process_.get(), INFINITE) == WAIT_OBJECT_0) GetExitCodeProcess(process_.get(), &code);
        return code <= 255 ? static_cast<int>(code) : 1;
    }

private:
    static long read_pipe(HANDLE h, char* b, std::size_t n) {
        DWORD got = 0;
        DWORD want = static_cast<DWORD>(n > 1 << 20 ? 1 << 20 : n);
        if (ReadFile(h, b, want, &got, nullptr)) return static_cast<long>(got);
        return GetLastError() == ERROR_BROKEN_PIPE ? 0 : -1;
    }
    Handle process_, job_, out_, err_;
};

} // namespace

SocketHandle listen_loopback(std::uint16_t port) {
    ensure_winsock();
    SOCKET s = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_NO_HANDLE_INHERIT);
    if (s == INVALID_SOCKET) throw std::runtime_error("socket creation failed");
    BOOL exclusive = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(s, 16) != 0) {
        closesocket(s);
        throw std::runtime_error("cannot listen on 127.0.0.1; is the port already in use?");
    }
    return static_cast<SocketHandle>(s);
}

std::uint16_t bound_port(SocketHandle listener) {
    sockaddr_in addr{};
    int len = sizeof(addr);
    if (getsockname(sock(listener), reinterpret_cast<sockaddr*>(&addr), &len) != 0) return 0;
    return ntohs(addr.sin_port);
}

SocketHandle accept_client(SocketHandle listener, int timeout_ms) {
    WSAPOLLFD p{sock(listener), POLLRDNORM, 0};
    if (WSAPoll(&p, 1, timeout_ms) <= 0) return invalid_socket;
    SOCKET c = accept(sock(listener), nullptr, nullptr);
    if (c == INVALID_SOCKET) return invalid_socket;
    SetHandleInformation(reinterpret_cast<HANDLE>(c), HANDLE_FLAG_INHERIT, 0);
    return static_cast<SocketHandle>(c);
}

void set_io_timeout(SocketHandle s, int timeout_ms) {
    DWORD t = static_cast<DWORD>(timeout_ms);
    setsockopt(sock(s), SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&t), sizeof(t));
    setsockopt(sock(s), SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&t), sizeof(t));
}

long receive_some(SocketHandle s, char* buffer, std::size_t size) {
    int want = size > static_cast<std::size_t>(std::numeric_limits<int>::max()) ? std::numeric_limits<int>::max() : static_cast<int>(size);
    int r = recv(sock(s), buffer, want, 0);
    return r == SOCKET_ERROR ? -1 : r;
}

bool send_all(SocketHandle s, const char* data, std::size_t size) {
    while (size) {
        int chunk = size > (1u << 20) ? (1 << 20) : static_cast<int>(size);
        int r = send(sock(s), data, chunk, 0);
        if (r == SOCKET_ERROR || r <= 0) return false;
        data += r;
        size -= static_cast<std::size_t>(r);
    }
    return true;
}

void close_socket(SocketHandle s) {
    if (s != invalid_socket) closesocket(sock(s));
}

std::unique_ptr<ChildProcess> spawn(const fs::path& executable, const std::vector<std::string>& args) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE out_r = nullptr, out_w = nullptr, err_r = nullptr, err_w = nullptr;
    if (!CreatePipe(&out_r, &out_w, &sa, 0)) throw std::runtime_error("pipe failed");
    Handle or_(out_r), ow(out_w);
    if (!CreatePipe(&err_r, &err_w, &sa, 0)) throw std::runtime_error("pipe failed");
    Handle er(err_r), ew(err_w);
    SetHandleInformation(or_.get(), HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(er.get(), HANDLE_FLAG_INHERIT, 0);
    Handle nul(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr));

    std::wstring cmd = quote(executable.wstring());
    for (size_t i = 1; i < args.size(); ++i) { cmd += L' '; cmd += quote(wide(args[i])); }
    if (cmd.size() >= 32767) throw std::runtime_error("command too long");

    Handle job(CreateJobObjectW(nullptr, nullptr));
    if (!job.get()) throw std::runtime_error("job object creation failed");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    // Only the three standard handles are inherited.
    HANDLE inherit[3] = {nul.get(), ow.get(), ew.get()};
    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
    std::vector<unsigned char> attr_buf(attr_size);
    auto attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buf.data());
    if (!InitializeProcThreadAttributeList(attrs, 1, 0, &attr_size) ||
        !UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof(inherit), nullptr, nullptr))
        throw std::runtime_error("process attribute setup failed");

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = nul.get();
    si.StartupInfo.hStdOutput = ow.get();
    si.StartupInfo.hStdError = ew.get();
    si.lpAttributeList = attrs;
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(executable.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                             CREATE_SUSPENDED | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                             nullptr, nullptr, &si.StartupInfo, &pi);
    DeleteProcThreadAttributeList(attrs);
    if (!ok) throw std::runtime_error("process launch failed");
    Handle process(pi.hProcess), thread(pi.hThread);
    if (!AssignProcessToJobObject(job.get(), process.get())) {
        TerminateProcess(process.get(), 1);
        throw std::runtime_error("job assignment failed");
    }
    ResumeThread(thread.get());
    return std::make_unique<WindowsChild>(process.release(), job.release(), or_.release(), er.release());
}

fs::path self_executable() {
    std::wstring buf(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0 || n >= buf.size()) throw std::runtime_error("cannot locate executable");
    buf.resize(n);
    return fs::path(buf);
}

void install_stop_handler() { SetConsoleCtrlHandler(on_console, TRUE); }

bool stop_requested() { return g_stop.load(); }

void secure_random(unsigned char* buffer, std::size_t size) {
    if (size > std::numeric_limits<ULONG>::max() ||
        BCryptGenRandom(nullptr, buffer, static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        throw std::runtime_error("secure random source unavailable");
}

bool open_local_url(const std::string& url) {
    if (url.rfind("http://127.0.0.1:", 0) != 0) return false;
    auto w = wide(url);
    auto r = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    return r > 32;
}

void write_private_file(const fs::path& path, const std::string& data) {
    if (data.size() > std::numeric_limits<DWORD>::max()) throw std::runtime_error("file too large");
    auto tmp = path;
    tmp += L".tmp-" + std::to_wstring(GetCurrentProcessId());
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot create private file");
    DWORD n = 0;
    bool ok = WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &n, nullptr) && n == data.size();
    if (!CloseHandle(h)) ok = false;
    if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) { DeleteFileW(tmp.c_str()); throw std::runtime_error("cannot write private file"); }
}

} // namespace nativeai::os
