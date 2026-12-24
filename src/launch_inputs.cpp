#include "launch_inputs.hpp"

#include <filesystem>

#include "http_media_url.hpp"

std::wstring launch::absolute_input(const std::wstring& input) {
    const std::filesystem::path path(input);
    if (input.empty() || path.is_absolute() || media::parse_http_media_url(input)) return input;
    std::error_code error;
    const auto absolute = std::filesystem::absolute(path, error);
    return error ? input : absolute.wstring();
}

std::wstring launch::encode(const std::vector<std::wstring>& inputs) {
    std::wstring payload;
    for (const auto& input : inputs) {
        if (input.empty()) continue;
        payload += input;
        payload += L'\0';
    }
    return payload;
}

std::optional<std::vector<std::wstring>> launch::decode(std::wstring_view payload) {
    if (payload.empty() || payload.size() > kMaxPayloadChars || payload.back() != L'\0') {
        return std::nullopt;
    }
    std::vector<std::wstring> inputs;
    for (size_t start = 0; start < payload.size();) {
        const size_t end = payload.find(L'\0', start);
        if (end == start) return std::nullopt;
        inputs.emplace_back(payload.substr(start, end - start));
        start = end + 1;
    }
    return inputs;
}
