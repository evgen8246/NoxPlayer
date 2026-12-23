#include "http_media_url.hpp"

#include <algorithm>
#include <cwctype>

namespace {

wchar_t ascii_lower(wchar_t c) {
    return c >= L'A' && c <= L'Z' ? c + (L'a' - L'A') : c;
}

bool same_ascii_case(std::wstring_view a, std::wstring_view b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
        [](wchar_t x, wchar_t y) { return ascii_lower(x) == y; });
}

bool valid_port(std::wstring_view port) {
    if (port.empty() || port.size() > 5) return false;
    unsigned value = 0;
    for (wchar_t c : port) {
        if (c < L'0' || c > L'9') return false;
        value = value * 10 + (c - L'0');
    }
    return value > 0 && value <= 65535;
}

bool valid_authority(std::wstring_view authority) {
    if (authority.empty() || authority.find_first_of(L"@%") != authority.npos) return false;
    if (authority.front() == L'[') {
        const auto end = authority.find(L']');
        if (end == authority.npos || end == 1) return false;
        const auto ipv6 = authority.substr(1, end - 1);
        if (ipv6.find(L':') == ipv6.npos || ipv6.find_first_not_of(L"0123456789ABCDEFabcdef:.") != ipv6.npos) return false;
        const auto suffix = authority.substr(end + 1);
        return suffix.empty() || (suffix.front() == L':' && valid_port(suffix.substr(1)));
    }
    const auto port = authority.find(L':');
    const auto host = authority.substr(0, port);
    if (host.empty()) return false;
    for (wchar_t c : host) {
        c = ascii_lower(c);
        if (!(c >= 128 || (c >= L'a' && c <= L'z') ||
              (c >= L'0' && c <= L'9') || c == L'.' || c == L'-')) return false;
    }
    return port == authority.npos || valid_port(authority.substr(port + 1));
}

}

std::optional<media::HttpMediaUrl> media::parse_http_media_url(std::wstring_view text) {
    constexpr std::wstring_view padding = L" \t\r\n";
    const auto begin = text.find_first_not_of(padding);
    if (begin == text.npos) return std::nullopt;
    text = text.substr(begin, text.find_last_not_of(padding) - begin + 1);
    if (text.size() > max_url_length || std::any_of(text.begin(), text.end(), [](wchar_t c) {
            return c <= L' ' || c == L'\x7f' || std::iswspace(c) || std::iswcntrl(c) ||
                   c == L'\\' || c == L'"' || c == L'<' || c == L'>';
        })) return std::nullopt;

    const auto scheme_end = text.find(L"://");
    const auto scheme = text.substr(0, scheme_end);
    if (scheme_end == text.npos ||
        (!same_ascii_case(scheme, L"http") && !same_ascii_case(scheme, L"https"))) return std::nullopt;
    const auto rest = text.substr(scheme_end + 3);
    const auto start_path = rest.find_first_of(L"/?#");
    const auto authority = rest.substr(0, start_path);
    if (!valid_authority(authority)) return std::nullopt;

    std::wstring_view path;
    if (start_path != rest.npos && rest[start_path] == L'/') {
        path = rest.substr(start_path);
        path = path.substr(0, path.find_first_of(L"?#"));
    }
    return HttpMediaUrl{text, authority, path};
}

std::wstring_view media::url_display_title(const HttpMediaUrl& url) {
    if (url.path.empty() || url.path.back() == L'/') return url.authority;
    return url.path.substr(url.path.rfind(L'/') + 1);
}

bool media::has_http_scheme(std::wstring_view url) {
    return same_ascii_case(url.substr(0, 7), L"http://") ||
           same_ascii_case(url.substr(0, 8), L"https://");
}
