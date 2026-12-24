#ifdef NDEBUG
#undef NDEBUG
#endif

#include "launch_inputs.hpp"

#include <cassert>
#include <filesystem>

int main() {
    using Inputs = std::vector<std::wstring>;
    const Inputs inputs{L"C:\\Видео\\a b.mkv", L"https://example.com/v.m3u8"};
    assert(launch::decode(launch::encode(inputs)) == inputs);
    assert(launch::decode(launch::encode({L"", L"x"})) == Inputs{L"x"});
    assert(!launch::decode(L""));
    assert(!launch::decode(L"unterminated"));
    assert(!launch::decode(std::wstring(L"a\0\0", 3)));
    assert(!launch::decode(std::wstring(launch::kMaxPayloadChars + 1, L'\0')));

    assert(launch::absolute_input(L"https://example.com/a") == L"https://example.com/a");
    const std::filesystem::path relative = launch::absolute_input(L"clip.mkv");
    assert(relative.is_absolute() && relative.filename() == L"clip.mkv");
}
