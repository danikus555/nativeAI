#pragma once
// Minimal strict JSON for the local API: request bodies are flat objects whose
// values are strings, integers, booleans or null. Anything else is rejected.
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace nativeai::json {

struct Null {};
using Value = std::variant<Null, bool, std::int64_t, std::string>;
using Object = std::map<std::string, Value>;

// Returns nullopt for malformed input, nesting, floats, duplicate keys,
// invalid UTF-8 or integers outside int64.
std::optional<Object> parse_flat_object(std::string_view text);

// JSON string literal with quotes. Output is ASCII; invalid UTF-8 becomes U+FFFD.
std::string quote(std::string_view utf8);

} // namespace nativeai::json
