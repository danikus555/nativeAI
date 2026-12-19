#pragma once
#include <ctime>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
namespace nativeai {
enum class LogLevel { activity, error };
using LogFields = std::initializer_list<std::pair<std::string_view,std::string_view>>;
// Only pass non-sensitive, application-controlled metadata. Never prompts, answers or raw engine output.
bool log_event(const std::filesystem::path& workspace, LogLevel level,
               std::string_view component, std::string_view event, LogFields fields = {},
               std::string_view session = {}, std::string_view request = {},
               std::time_t now = std::time(nullptr), bool force_rotation = false) noexcept;
// Short reason for the most recent failed log_event in this thread (no paths or data).
std::string last_log_error();
}
