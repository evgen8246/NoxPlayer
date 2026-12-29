#include "log_redaction.hpp"

#include <algorithm>
#include <cctype>

namespace {
size_t url_scheme_length(std::string_view text) {
    if (text.empty() || !std::isalpha(static_cast<unsigned char>(text.front()))) return 0;
    size_t length = 1;
    while (length < text.size()) {
        const auto c = static_cast<unsigned char>(text[length]);
        if (!std::isalnum(c) && c != '+' && c != '-' && c != '.') break;
        ++length;
    }
    return text.substr(length).starts_with("://") ? length + 3 : 0;
}

bool url_end(char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}
}

std::string redact_log_urls(std::string_view text) {
    std::string result;
    bool scheme_start = true;
    while (!text.empty()) {
        const size_t scheme = scheme_start ? url_scheme_length(text) : 0;
        if (!scheme) {
            const auto c = static_cast<unsigned char>(text.front());
            scheme_start = !std::isalnum(c) && c != '+' && c != '-' && c != '.';
            result += text.front();
            text.remove_prefix(1);
            continue;
        }

        result.append(text.substr(0, scheme));
        text.remove_prefix(scheme);
        size_t end = 0;
        while (end < text.size() && !url_end(text[end])) ++end;
        const auto url = text.substr(0, end);
        auto authority = url.substr(0, url.find_first_of("/?#"));
        if (const auto at = authority.rfind('@'); at != authority.npos) authority.remove_prefix(at + 1);
        const bool valid_host = !authority.empty() && std::all_of(authority.begin(), authority.end(), [](char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                   c == ':' || c == '[' || c == ']';
        });
        result.append(valid_host ? authority : "[redacted]");
        result += "/[redacted]";
        text.remove_prefix(end);
        scheme_start = true;
    }
    return result;
}
