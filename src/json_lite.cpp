#include "nativeai/json_lite.hpp"

#include <cstdio>
#include <limits>

namespace nativeai::json {
namespace {

void append_utf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// Decodes one UTF-8 sequence at s[i]; returns code point or nullopt and advances i.
std::optional<std::uint32_t> next_utf8(std::string_view s, std::size_t& i) {
    auto b = static_cast<unsigned char>(s[i]);
    if (b < 0x80) { ++i; return b; }
    int len = (b >> 5) == 0x6 ? 2 : (b >> 4) == 0xE ? 3 : (b >> 3) == 0x1E ? 4 : 0;
    if (!len || i + static_cast<std::size_t>(len) > s.size()) { ++i; return std::nullopt; }
    std::uint32_t cp = b & (0x7F >> len);
    for (int k = 1; k < len; ++k) {
        auto c = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);
        if ((c & 0xC0) != 0x80) { ++i; return std::nullopt; }
        cp = (cp << 6) | (c & 0x3F);
    }
    static constexpr std::uint32_t min_for_len[] = {0, 0, 0x80, 0x800, 0x10000};
    if (cp < min_for_len[len] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) { ++i; return std::nullopt; }
    i += static_cast<std::size_t>(len);
    return cp;
}

class Parser {
public:
    explicit Parser(std::string_view t) : t_(t) {}

    std::optional<Object> object() {
        Object out;
        ws();
        if (!eat('{')) return std::nullopt;
        ws();
        if (eat('}')) return finish(std::move(out));
        for (;;) {
            ws();
            auto key = string();
            if (!key) return std::nullopt;
            ws();
            if (!eat(':')) return std::nullopt;
            ws();
            auto v = value();
            if (!v) return std::nullopt;
            if (!out.emplace(std::move(*key), std::move(*v)).second) return std::nullopt;
            ws();
            if (eat('}')) return finish(std::move(out));
            if (!eat(',')) return std::nullopt;
        }
    }

private:
    std::optional<Object> finish(Object o) {
        ws();
        return p_ == t_.size() ? std::optional<Object>(std::move(o)) : std::nullopt;
    }
    void ws() { while (p_ < t_.size() && (t_[p_] == ' ' || t_[p_] == '\t' || t_[p_] == '\n' || t_[p_] == '\r')) ++p_; }
    bool eat(char c) { if (p_ < t_.size() && t_[p_] == c) { ++p_; return true; } return false; }
    bool literal(std::string_view w) { if (t_.substr(p_, w.size()) == w) { p_ += w.size(); return true; } return false; }

    std::optional<Value> value() {
        if (p_ >= t_.size()) return std::nullopt;
        char c = t_[p_];
        if (c == '"') { auto s = string(); if (!s) return std::nullopt; return Value{std::move(*s)}; }
        if (literal("true")) return Value{true};
        if (literal("false")) return Value{false};
        if (literal("null")) return Value{Null{}};
        if (c == '-' || (c >= '0' && c <= '9')) return integer();
        return std::nullopt;
    }

    std::optional<Value> integer() {
        bool neg = eat('-');
        if (p_ >= t_.size() || t_[p_] < '0' || t_[p_] > '9') return std::nullopt;
        if (t_[p_] == '0' && p_ + 1 < t_.size() && t_[p_ + 1] >= '0' && t_[p_ + 1] <= '9') return std::nullopt;
        std::uint64_t v = 0;
        const std::uint64_t limit = neg ? 9223372036854775808ULL : 9223372036854775807ULL;
        while (p_ < t_.size() && t_[p_] >= '0' && t_[p_] <= '9') {
            std::uint64_t d = static_cast<std::uint64_t>(t_[p_++] - '0');
            if (v > (limit - d) / 10) return std::nullopt;
            v = v * 10 + d;
        }
        if (p_ < t_.size() && (t_[p_] == '.' || t_[p_] == 'e' || t_[p_] == 'E')) return std::nullopt;
        if (neg) return Value{v == 9223372036854775808ULL ? std::numeric_limits<std::int64_t>::min() : -static_cast<std::int64_t>(v)};
        return Value{static_cast<std::int64_t>(v)};
    }

    std::optional<std::uint32_t> hex4() {
        if (p_ + 4 > t_.size()) return std::nullopt;
        std::uint32_t v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = t_[p_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<std::uint32_t>(c - 'A' + 10);
            else return std::nullopt;
        }
        return v;
    }

    std::optional<std::string> string() {
        if (!eat('"')) return std::nullopt;
        std::string out;
        while (p_ < t_.size()) {
            auto c = static_cast<unsigned char>(t_[p_]);
            if (c == '"') { ++p_; return out; }
            if (c < 0x20) return std::nullopt;
            if (c == '\\') {
                ++p_;
                if (p_ >= t_.size()) return std::nullopt;
                char e = t_[p_++];
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        auto hi = hex4();
                        if (!hi) return std::nullopt;
                        std::uint32_t cp = *hi;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            if (!literal("\\u")) return std::nullopt;
                            auto lo = hex4();
                            if (!lo || *lo < 0xDC00 || *lo > 0xDFFF) return std::nullopt;
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (*lo - 0xDC00);
                        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                            return std::nullopt;
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default: return std::nullopt;
                }
                continue;
            }
            std::size_t start = p_;
            if (!next_utf8(t_, p_)) return std::nullopt;
            out.append(t_.substr(start, p_ - start));
        }
        return std::nullopt;
    }

    std::string_view t_;
    std::size_t p_ = 0;
};

} // namespace

std::optional<Object> parse_flat_object(std::string_view text) { return Parser(text).object(); }

std::string quote(std::string_view s) {
    std::string out = "\"";
    out.reserve(s.size() + 2);
    char buf[16];
    auto escape = [&](std::uint32_t u) { std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(u)); out += buf; };
    for (std::size_t i = 0; i < s.size();) {
        auto cp = next_utf8(s, i);
        std::uint32_t c = cp.value_or(0xFFFD);
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20 || (c >= 0x7F && c < 0x10000)) escape(c);
        else if (c >= 0x10000) {
            std::uint32_t v = c - 0x10000;
            escape(0xD800 + (v >> 10));
            escape(0xDC00 + (v & 0x3FF));
        } else out += static_cast<char>(c);
    }
    out += '"';
    return out;
}

} // namespace nativeai::json
