// Native local web service: the same HTML UI and /v1 API on Windows, Linux and macOS.
// Port of the former Python Docker transport. Single owner, loopback only.
// The NativeAI CLI remains the application boundary: every action runs a fixed
// CLI command as a child process, so admission and policy stay in one place.
#include "nativeai/server.hpp"

#include "nativeai/json_lite.hpp"
#include "nativeai/os_service.hpp"
#include "nativeai/sha256.hpp"

#include <algorithm>
#include <cstdlib>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <semaphore>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace nativeai {
namespace fs = std::filesystem;
namespace {

constexpr std::size_t kMaxHeader = 16384;
constexpr std::size_t kMaxBody = 16384;
constexpr std::size_t kMaxDrain = 65536;
constexpr std::size_t kMaxOutput = 1024 * 1024;
constexpr int kIoTimeoutMs = 10000;
constexpr auto kCommandTimeout = std::chrono::seconds(15);
constexpr auto kInferenceTimeout = std::chrono::seconds(600);

std::atomic<bool> g_shutdown{false};

// ---------- small helpers ----------

std::string lower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

std::string trim(const std::string& s) {
    auto b = s.find_first_not_of(" \t");
    if (b == std::string::npos) return {};
    auto e = s.find_last_not_of(" \t");
    return s.substr(b, e - b + 1);
}

bool constant_time_equal(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

std::string random_token() {
    unsigned char raw[32];
    os::secure_random(raw, sizeof(raw));
    static constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    // base64url without padding
    for (std::size_t i = 0; i < sizeof(raw); i += 3) {
        std::uint32_t v = std::uint32_t(raw[i]) << 16;
        if (i + 1 < sizeof(raw)) v |= std::uint32_t(raw[i + 1]) << 8;
        if (i + 2 < sizeof(raw)) v |= raw[i + 2];
        out += alphabet[(v >> 18) & 63];
        out += alphabet[(v >> 12) & 63];
        if (i + 1 < sizeof(raw)) out += alphabet[(v >> 6) & 63];
        if (i + 2 < sizeof(raw)) out += alphabet[v & 63];
    }
    return out;
}

// Drops an incomplete UTF-8 sequence at the end of a growing buffer so that
// streamed snapshots stay a prefix of the final text.
std::string complete_utf8_prefix(const std::string& s) {
    std::size_t n = s.size();
    std::size_t back = 0;
    while (back < 3 && back < n && (static_cast<unsigned char>(s[n - 1 - back]) & 0xC0) == 0x80) ++back;
    if (back < n) {
        auto lead = static_cast<unsigned char>(s[n - 1 - back]);
        std::size_t need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        if (need > back + 1) return s.substr(0, n - 1 - back);
    }
    return s;
}

std::string read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) throw std::runtime_error("UI file missing");
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void replace_once(std::string& s, const std::string& from, const std::string& to) {
    auto at = s.find(from);
    if (at != std::string::npos) s.replace(at, from.size(), to);
}

// ---------- child command execution ----------

struct CommandResult {
    int exit = 1;
    bool stopped = false;
    std::string reason; // empty = none
    std::string text;
    std::string log;
};

using Snapshot = std::function<void(const std::string& text, const std::string& log)>;

CommandResult run_command(const fs::path& cli, std::vector<std::string> args, const fs::path& workspace,
                          std::chrono::seconds timeout, const std::atomic<bool>* cancel = nullptr,
                          const Snapshot& update = {}) {
    args.insert(args.begin(), cli.string());
    args.push_back("--workspace");
    args.push_back(workspace.string());
    auto child = os::spawn(cli, args);

    struct Capture {
        std::mutex m;
        std::condition_variable cv;
        std::string out, err;
        int open = 2;
        bool overflow = false;
    } cap;
    auto reader = [&](bool is_out) {
        char buf[8192];
        for (;;) {
            long n = is_out ? child->read_stdout(buf, sizeof(buf)) : child->read_stderr(buf, sizeof(buf));
            if (n <= 0) break;
            std::lock_guard lock(cap.m);
            auto& target = is_out ? cap.out : cap.err;
            if (target.size() + static_cast<std::size_t>(n) > kMaxOutput) cap.overflow = true;
            else target.append(buf, static_cast<std::size_t>(n));
            cap.cv.notify_all();
        }
        std::lock_guard lock(cap.m);
        --cap.open;
        cap.cv.notify_all();
    };
    std::thread out_thread(reader, true), err_thread(reader, false);

    CommandResult result;
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    {
        std::unique_lock lock(cap.m);
        while (cap.open > 0) {
            if (g_shutdown.load() || (cancel && cancel->load())) { result.stopped = true; result.reason = "cancelled"; break; }
            if (std::chrono::steady_clock::now() >= deadline) { result.reason = "timeout"; break; }
            if (cap.overflow) { result.reason = "output_limit"; break; }
            if (update) {
                auto t = complete_utf8_prefix(cap.out), l = complete_utf8_prefix(cap.err);
                lock.unlock();
                update(t, l);
                lock.lock();
            }
            cap.cv.wait_for(lock, std::chrono::milliseconds(100));
        }
    }
    if (!result.reason.empty()) child->terminate();
    out_thread.join();
    err_thread.join();
    result.exit = child->wait();
    if (result.reason.empty() && cap.overflow) result.reason = "output_limit";
    result.text = std::move(cap.out);
    result.log = std::move(cap.err);
    return result;
}

std::string result_json(const CommandResult& r) {
    return "{\"exit\":" + std::to_string(r.exit) + ",\"stopped\":" + (r.stopped ? "true" : "false") +
           ",\"reason\":" + (r.reason.empty() ? std::string("null") : json::quote(r.reason)) +
           ",\"text\":" + json::quote(r.text) + ",\"log\":" + json::quote(r.log) + "}";
}

// ---------- HTTP ----------

struct Request {
    std::string method, path;
    std::multimap<std::string, std::string> headers; // lower-case names
    std::optional<std::size_t> content_length;
    bool bad_length = false;
    std::string body;
    bool body_too_large = false;

    std::vector<std::string> all(const std::string& name) const {
        std::vector<std::string> v;
        auto [b, e] = headers.equal_range(name);
        for (auto it = b; it != e; ++it) v.push_back(it->second);
        return v;
    }
    std::optional<std::string> one(const std::string& name) const {
        auto v = all(name);
        if (v.empty()) return std::nullopt;
        return v.front();
    }
};

struct Response {
    int code = 200;
    std::string body;
    std::string mime = "application/json";
    bool set_cookie = false;
};

Response error(int code, const std::string& message) {
    return {code, "{\"code\":" + std::to_string(code) + ",\"message\":" + json::quote(message) + "}"};
}

const char* status_text(int code) {
    switch (code) {
        case 200: return "OK"; case 202: return "Accepted"; case 400: return "Bad Request";
        case 401: return "Unauthorized"; case 403: return "Forbidden"; case 404: return "Not Found";
        case 405: return "Method Not Allowed"; case 409: return "Conflict"; case 413: return "Payload Too Large";
        case 422: return "Unprocessable Entity"; case 429: return "Too Many Requests"; default: return "Internal Server Error";
    }
}

std::optional<Request> read_request(os::SocketHandle s) {
    std::string data;
    char buf[4096];
    std::size_t header_end = std::string::npos;
    while (header_end == std::string::npos) {
        long n = os::receive_some(s, buf, sizeof(buf));
        if (n <= 0) return std::nullopt;
        data.append(buf, static_cast<std::size_t>(n));
        header_end = data.find("\r\n\r\n");
        if (header_end == std::string::npos && data.size() > kMaxHeader) return std::nullopt;
    }
    if (header_end > kMaxHeader) return std::nullopt;
    Request r;
    std::istringstream head(data.substr(0, header_end));
    std::string line;
    if (!std::getline(head, line)) return std::nullopt;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    auto sp1 = line.find(' '), sp2 = line.rfind(' ');
    if (sp1 == std::string::npos || sp2 == sp1 || line.compare(sp2 + 1, 7, "HTTP/1.") != 0) return std::nullopt;
    r.method = line.substr(0, sp1);
    r.path = line.substr(sp1 + 1, sp2 - sp1 - 1);
    while (std::getline(head, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto colon = line.find(':');
        if (colon == std::string::npos || colon == 0) return std::nullopt;
        r.headers.emplace(lower(line.substr(0, colon)), trim(line.substr(colon + 1)));
    }
    auto lengths = r.all("content-length");
    if (lengths.size() > 1) r.bad_length = true;
    if (lengths.size() == 1) {
        const auto& v = lengths.front();
        if (v.empty() || v.size() > 9 || v.find_first_not_of("0123456789") != std::string::npos) r.bad_length = true;
        else r.content_length = static_cast<std::size_t>(std::stoul(v));
    }
    std::string rest = data.substr(header_end + 4);
    if (r.content_length && !r.bad_length) {
        std::size_t want = *r.content_length;
        if (want > kMaxBody) r.body_too_large = true;
        if (want <= kMaxDrain) {
            while (rest.size() < want) {
                long n = os::receive_some(s, buf, sizeof(buf));
                if (n <= 0) return std::nullopt;
                rest.append(buf, static_cast<std::size_t>(n));
            }
            if (!r.body_too_large) r.body = rest.substr(0, want);
        }
    }
    return r;
}

void write_response(os::SocketHandle s, const Response& resp, const std::string& token) {
    std::string head = "HTTP/1.1 " + std::to_string(resp.code) + " " + status_text(resp.code) + "\r\n";
    head += "Content-Type: " + resp.mime + "\r\n";
    head += "Content-Length: " + std::to_string(resp.body.size()) + "\r\n";
    head += "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n";
    head += "Referrer-Policy: no-referrer\r\nConnection: close\r\n";
    if (resp.set_cookie) head += "Set-Cookie: nativeai=" + token + "; HttpOnly; SameSite=Strict; Path=/\r\n";
    head += "\r\n";
    if (os::send_all(s, head.data(), head.size())) os::send_all(s, resp.body.data(), resp.body.size());
}

struct InvalidRequest : std::runtime_error { using std::runtime_error::runtime_error; };
struct TooLarge : std::runtime_error { using std::runtime_error::runtime_error; };

// ---------- service ----------

struct Job {
    std::string id;
    std::string state = "running";
    std::string text, log;
    CommandResult result;
    std::atomic<bool> cancel{false};
};

class Service {
public:
    Service(ServeOptions o, std::string token, std::uint16_t port)
        : opt_(std::move(o)), token_(std::move(token)), port_(port),
          host_("127.0.0.1:" + std::to_string(port)), origin_("http://" + host_) {}

    Response handle(const Request& r) {
        try {
            return dispatch(r);
        } catch (const TooLarge&) {
            return error(413, "request too large");
        } catch (const InvalidRequest&) {
            return error(422, "invalid request");
        } catch (const std::exception&) {
            return error(500, "internal service error");
        }
    }

    const std::string& token() const { return token_; }

    void cancel_all() {
        std::lock_guard lock(m_);
        for (auto& [id, job] : jobs_) job->cancel.store(true);
    }

    bool any_running() {
        std::lock_guard lock(m_);
        return running_locked();
    }

private:
    bool running_locked() const {
        return std::any_of(jobs_.begin(), jobs_.end(), [](const auto& j) { return j.second->state == "running"; });
    }

    std::map<std::string, std::string> models() const {
        std::map<std::string, std::string> by_name;
        std::error_code ec;
        fs::directory_iterator it(opt_.workspace / "IN" / "MODELS", ec), end;
        for (; !ec && it != end && by_name.size() < 256; it.increment(ec)) {
            auto st = it->symlink_status(ec);
            if (ec || !fs::is_regular_file(st)) continue;
            auto name = it->path().filename().u8string();
            std::string n(name.begin(), name.end());
            if (it->path().extension() != ".gguf" || n.size() > 255) continue;
            if (std::any_of(n.begin(), n.end(), [](char c) { auto u = static_cast<unsigned char>(c); return u < 32 || u == 127; })) continue;
            by_name.emplace(n, sha256_hex(n));
        }
        return by_name;
    }

    static std::int64_t number(const json::Object& body, const std::string& name, std::int64_t def, std::int64_t low, std::int64_t high) {
        auto it = body.find(name);
        if (it == body.end()) return def;
        auto v = std::get_if<std::int64_t>(&it->second);
        if (!v || *v < low || *v > high) throw InvalidRequest(name);
        return *v;
    }

    json::Object parse_body(const Request& r) const {
        if (r.body_too_large) throw TooLarge("body");
        if (r.one("transfer-encoding") || r.bad_length || !r.content_length) throw InvalidRequest("length");
        auto type = lower(r.one("content-type").value_or(""));
        if (type.substr(0, type.find(';')) != "application/json") throw InvalidRequest("type");
        auto obj = json::parse_flat_object(r.body);
        if (!obj) throw InvalidRequest("json");
        return *obj;
    }

    std::vector<std::string> inference_args(const json::Object& body, bool inspect) const {
        static const std::vector<std::string> inspect_keys{"model_id", "context", "gpu_layers"};
        static const std::vector<std::string> run_keys{"model_id", "context", "prompt", "max_output_tokens", "threads", "seed", "gpu_layers"};
        const auto& allowed = inspect ? inspect_keys : run_keys;
        for (const auto& [k, v] : body)
            if (std::find(allowed.begin(), allowed.end(), k) == allowed.end()) throw InvalidRequest("unknown field");
        auto id_it = body.find("model_id");
        auto id = id_it == body.end() ? nullptr : std::get_if<std::string>(&id_it->second);
        if (!id) throw InvalidRequest("model");
        std::string model;
        for (const auto& [name, mid] : models()) if (mid == *id) model = name;
        if (model.empty()) throw InvalidRequest("unknown model");
        auto context = number(body, "context", 2048, 128, 8192);
        std::vector<std::string> args{inspect ? "inspect" : "run", "--model", model, "--context", std::to_string(context), "--gpu-layers", std::to_string(number(body, "gpu_layers", 0, 0, 257))};
        if (inspect) return args;
        auto p_it = body.find("prompt");
        auto prompt = p_it == body.end() ? nullptr : std::get_if<std::string>(&p_it->second);
        auto tokens = number(body, "max_output_tokens", 256, 1, 2048);
        if (!prompt || prompt->find_first_not_of(" \t\r\n\f\v") == std::string::npos || prompt->find('\0') != std::string::npos ||
            prompt->size() > 4000 || static_cast<std::int64_t>(prompt->size()) + tokens + 64 > context)
            throw InvalidRequest("invalid prompt or context");
        args.insert(args.end(), {"--prompt", *prompt, "--tokens", std::to_string(tokens)});
        if (body.count("threads")) args.insert(args.end(), {"--threads", std::to_string(number(body, "threads", 1, 1, 1024))});
        if (body.count("seed")) args.insert(args.end(), {"--seed", std::to_string(number(body, "seed", 0, 0, 4294967294LL))});
        return args;
    }

    bool authorized(const Request& r) const {
        if (auto a = r.one("authorization"); a && a->rfind("Bearer ", 0) == 0 && constant_time_equal(a->substr(7), token_)) return true;
        for (const auto& c : r.all("cookie")) {
            std::size_t pos = 0;
            while (pos <= c.size()) {
                auto end = c.find(';', pos);
                auto part = trim(c.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
                if (part.rfind("nativeai=", 0) == 0 && constant_time_equal(part.substr(9), token_)) return true;
                if (end == std::string::npos) break;
                pos = end + 1;
            }
        }
        return false;
    }

    std::string job_json(const Job& j) const {
        std::string s = "{\"job_id\":" + json::quote(j.id) + ",\"state\":" + json::quote(j.state) +
                        ",\"text\":" + json::quote(j.text) + ",\"log\":" + json::quote(j.log);
        if (j.state != "running")
            s += ",\"exit\":" + std::to_string(j.result.exit) + ",\"stopped\":" + (j.result.stopped ? "true" : "false") +
                 ",\"reason\":" + (j.result.reason.empty() ? std::string("null") : json::quote(j.result.reason));
        return s + "}";
    }

    fs::path ui_file(const char* name) const { return opt_.ui_dir / name; }

    Response dispatch(const Request& r) {
        auto hosts = r.all("host");
        auto origin = r.one("origin");
        if (hosts.size() != 1 || (hosts[0] != host_ && hosts[0] != "localhost:" + std::to_string(port_)))
            return error(403, "host or origin rejected");
        const std::string expected_origin = "http://" + hosts[0];
        if (origin && *origin != expected_origin) return error(403, "host or origin rejected");
        if (auto site = r.one("sec-fetch-site"); site && *site != "same-origin" && *site != "none")
            return error(403, "cross-site request rejected");

        const auto& m = r.method;
        const auto& p = r.path;
        if (m == "GET" && p == "/") {
            auto html = read_file(ui_file("index.html"));
            replace_once(html, "default-src 'none';", "default-src 'none'; connect-src 'self';");
            replace_once(html, "script-src 'unsafe-inline'", "script-src 'unsafe-inline' 'self'");
            replace_once(html, "<script>\n", "<script src=\"/web-bridge.js\"></script><script>\n");
            Response resp{200, html, "text/html; charset=utf-8", true};
            return resp;
        }
        if (m == "GET" && p == "/web-bridge.js") return {200, read_file(ui_file("web-bridge.js")), "text/javascript; charset=utf-8"};
        if (!authorized(r)) return error(401, "authentication required");
        if (m != "GET" && origin != expected_origin) {
            auto a = r.one("authorization");
            if (!a || !constant_time_equal(*a, "Bearer " + token_)) return error(403, "origin required");
        }
        if (m == "GET" && p == "/v1/health")
            return {200, "{\"status\":\"ready\",\"backend\":\"cpu\",\"transport\":\"native\","
                         "\"models_label\":\"IN/MODELS in the NativeAI workspace\","
                         "\"models_hint\":\"Copy trusted GGUF files into IN/MODELS in the NativeAI workspace, then Refresh models.\"}"};
        if (m == "GET" && p == "/v1/models") {
            std::string out = "[";
            for (const auto& [name, id] : models()) {
                if (out.size() > 1) out += ',';
                out += "{\"id\":" + json::quote(id) + ",\"name\":" + json::quote(name) + ",\"architecture\":\"unvalidated\"}";
            }
            return {200, out + "]"};
        }
        if (p.rfind("/v1/jobs/", 0) == 0) {
            std::lock_guard lock(m_);
            auto it = jobs_.find(p.substr(9));
            if (it == jobs_.end()) return error(404, "unknown job");
            if (m == "DELETE") it->second->cancel.store(true);
            else if (m != "GET") return error(405, "method not allowed");
            return {m == "DELETE" ? 202 : 200, job_json(*it->second)};
        }
        if (m == "POST" && p == "/v1/inferences") {
            auto args = inference_args(parse_body(r), false);
            std::lock_guard admission(admission_);
            std::lock_guard lock(m_);
            if (running_locked()) return error(409, "inference already running");
            jobs_.clear();
            auto job = std::make_shared<Job>();
            job->id = random_token();
            jobs_[job->id] = job;
            auto body = job_json(*job);
            std::thread([this, job, args]() mutable { work(job, std::move(args)); }).detach();
            return {202, body};
        }
        std::vector<std::string> args;
        if (m == "GET" && (p == "/v1/telemetry" || p == "/v1/status")) args = {p == "/v1/telemetry" ? "telemetry" : "status"};
        if (m == "POST" && p == "/v1/inspect") args = inference_args(parse_body(r), true);
        bool reserve = false;
        if (m == "POST" && p == "/v1/reserve") {
            auto body = parse_body(r);
            if (body.size() != 1 || !body.count("percent")) throw InvalidRequest("invalid reserve");
            args = {"set-reserve", "--percent", std::to_string(number(body, "percent", 25, 10, 90))};
            reserve = true;
        }
        if (args.empty()) return error(404, "not implemented");
        if (!commands_.try_acquire()) return error(429, "busy");
        struct Release { std::counting_semaphore<2>& s; ~Release() { s.release(); } } release{commands_};
        if (reserve) {
            // Serialize the reserve change with inference admission.
            std::lock_guard admission(admission_);
            if (any_running()) return error(409, "inference running");
            return {200, result_json(run_command(opt_.cli, args, opt_.workspace, kCommandTimeout))};
        }
        return {200, result_json(run_command(opt_.cli, args, opt_.workspace, kCommandTimeout))};
    }

    void work(const std::shared_ptr<Job>& job, std::vector<std::string> args) {
        CommandResult result;
        try {
            result = run_command(opt_.cli, std::move(args), opt_.workspace, kInferenceTimeout, &job->cancel,
                                 [&](const std::string& t, const std::string& l) {
                                     std::lock_guard lock(m_);
                                     job->text = t;
                                     job->log = l;
                                 });
        } catch (const std::exception&) {
            result.exit = 1;
            result.reason = "engine_error";
        }
        std::lock_guard lock(m_);
        job->text = result.text;
        job->log = result.log;
        job->result = result;
        job->state = result.stopped ? "cancelled" : (result.exit == 0 && result.reason.empty()) ? "completed" : "failed";
    }

    ServeOptions opt_;
    std::string token_;
    std::uint16_t port_;
    std::string host_, origin_;
    std::mutex m_;
    std::mutex admission_;
    std::counting_semaphore<2> commands_{2};
    std::map<std::string, std::shared_ptr<Job>> jobs_;
};

fs::path find_ui_dir(const fs::path& exe) {
    const auto dir = exe.parent_path();
    for (const auto& candidate : {dir / ".." / "ui", dir / ".." / ".." / "ui", dir / "ui"}) {
        std::error_code ec;
        if (fs::is_regular_file(candidate / "index.html", ec) && fs::is_regular_file(candidate / "web-bridge.js", ec))
            return fs::weakly_canonical(candidate);
    }
    throw std::runtime_error("UI folder not found next to the NativeAI executable");
}

} // namespace

int serve(const ServeOptions& in) {
    ServeOptions opt = in;
    const auto self = os::self_executable();
    if (opt.cli.empty()) opt.cli = self;
    if (opt.ui_dir.empty()) opt.ui_dir = find_ui_dir(self);
    opt.workspace = fs::absolute(opt.workspace);

    auto init = run_command(opt.cli, {"start"}, opt.workspace, kCommandTimeout);
    if (init.exit != 0) {
        std::cerr << "NativeAI: workspace initialization failed\n" << init.log;
        return 1;
    }
    os::install_stop_handler();
    const auto listener = os::listen_loopback(opt.port);
    struct CloseListener { os::SocketHandle s; ~CloseListener() { os::close_socket(s); } } close_listener{listener};
    const auto port = os::bound_port(listener);
    Service service(opt, random_token(), port);
    const auto token_file = opt.workspace / "SETTINGS" / "api-token";
    os::write_private_file(token_file, service.token() + "\n");

    std::cout << "NativeAI ready at http://127.0.0.1:" << port << "/\n"
              << "Local API token (for other local programs): SETTINGS/api-token in the workspace\n"
              << "Press Ctrl-C to stop.\n" << std::flush;
    if (opt.open_browser && !os::open_local_url("http://127.0.0.1:" + std::to_string(port) + "/"))
        std::cout << "Open the address above in a web browser.\n" << std::flush;

    std::counting_semaphore<8> slots{8};
    std::atomic<int> active{0};
    while (!os::stop_requested()) {
        auto client = os::accept_client(listener, 250);
        if (client == os::invalid_socket) continue;
        if (!slots.try_acquire()) { os::close_socket(client); continue; }
        ++active;
        std::thread([&service, &slots, &active, client]() {
            os::set_io_timeout(client, kIoTimeoutMs);
            try {
                if (auto req = read_request(client)) write_response(client, service.handle(*req), service.token());
                else write_response(client, error(400, "malformed request"), service.token());
            } catch (const std::exception&) {
            }
            os::close_socket(client);
            slots.release();
            --active;
        }).detach();
    }

    g_shutdown.store(true);
    service.cancel_all();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while ((active.load() > 0 || service.any_running()) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::error_code ec;
    fs::remove(token_file, ec);
    std::cout << "NativeAI stopped.\n" << std::flush;
    // Detached request or job threads still running after the grace period
    // reference this stack frame; end the process instead of unwinding it.
    if (active.load() > 0 || service.any_running()) std::_Exit(0);
    return 0;
}

} // namespace nativeai
