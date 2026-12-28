#include "media_inputs.hpp"

#include <algorithm>
#include <string_view>

namespace fs = std::filesystem;

// Explorer returns either one absolute path or a directory followed by names.
std::vector<std::wstring> media::dialog_selection(std::span<const wchar_t> buffer) {
    if (buffer.empty()) return {};
    std::wstring_view remaining(buffer.data(), buffer.size());
    const auto end = remaining.find(L'\0');
    if (end == 0 || end == remaining.npos) return {};
    const std::wstring first(remaining.substr(0, end));
    remaining.remove_prefix(end + 1);
    if (remaining.empty() || remaining.front() == L'\0') return {first};

    std::vector<std::wstring> paths;
    const fs::path directory(first);
    while (!remaining.empty() && remaining.front() != L'\0') {
        const auto length = remaining.find(L'\0');
        if (length == remaining.npos) return {};
        paths.push_back((directory / remaining.substr(0, length)).wstring());
        remaining.remove_prefix(length + 1);
    }
    return paths;
}

namespace {
bool video(const fs::path& file) {
    const auto ext = file.extension().native();
    return std::ranges::any_of(media::video_extensions, [&](std::u8string_view allowed) {
        return std::equal(ext.begin(), ext.end(), allowed.begin(), allowed.end(), [](auto c, auto d) {
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            return c == d;
        });
    });
}

bool natural_less(const fs::path& left, const fs::path& right) {
    using View = std::basic_string_view<fs::path::value_type>;
    auto digit = [](auto c) { return c >= '0' && c <= '9'; };
    auto number = [&](View& text) {
        size_t count = 0;
        while (count < text.size() && digit(text[count])) ++count;
        auto part = text.substr(0, count);
        text.remove_prefix(count);
        while (!part.empty() && part.front() == '0') part.remove_prefix(1);
        return part;
    };
    View a(left.native()), b(right.native());
    while (!a.empty() && !b.empty()) {
        if (digit(a.front()) && digit(b.front())) {
            const auto x = number(a), y = number(b);
            if (x.size() != y.size()) return x.size() < y.size();
            if (x != y) return x < y;
        } else {
            if (a.front() != b.front()) return a.front() < b.front();
            a.remove_prefix(1);
            b.remove_prefix(1);
        }
    }
    if (a.empty() != b.empty()) return a.empty();
    return left.native() < right.native();
}
}

media::Paths media::expand(const Paths& inputs, std::stop_token stop) {
    Paths out;
    for (const auto& input : inputs) {
        if (stop.stop_requested()) return {};
        if (input.empty()) continue;
        std::error_code ec;
        if (!fs::is_directory(input, ec)) {
            // Explicit files and stream URLs are handled by libmpv.
            out.push_back(input);
            continue;
        }
        const auto start = out.size();
        for (fs::directory_iterator it(input, ec), end; !ec && it != end; it.increment(ec)) {
            if (stop.stop_requested()) return {};
            std::error_code status;
            if (video(it->path()) && it->is_regular_file(status)) out.push_back(it->path());
        }
        if (stop.stop_requested()) return {};
        std::sort(out.begin() + start, out.end(), natural_less);
    }
    return out;
}
