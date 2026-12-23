#ifdef NDEBUG
#undef NDEBUG
#endif

#include "json_text.hpp"

#include <cassert>

int main() {
    using json_text::string_field;
    constexpr auto simple = R"({"url":"https://a/b"})";
    assert(string_field(simple, "url") == "https://a/b");
    assert(string_field("{ \"url\" \r\n : \t\"x\"}", "url") == "x");
    // A value equal to the key name is skipped; the real key follows.
    constexpr auto matching_value = R"({"title":"url","url":"y"})";
    assert(string_field(matching_value, "url") == "y");
    constexpr auto number = R"({"url":5})";
    assert(string_field(number, "url").empty());
    constexpr auto missing = R"({"other":"z"})";
    assert(string_field(missing, "url").empty());
    constexpr auto escaped = R"({"t":"a\"b\\c\/d\n"})";
    assert(string_field(escaped, "t") == "a\"b\\c/d\n");
    constexpr auto unicode = R"({"t":"\u0416\ud83d\ude00"})";
    assert(string_field(unicode, "t") == "\xD0\x96\xF0\x9F\x98\x80");
    constexpr auto invalid_unicode = R"({"t":"a\uZZ"})";
    assert(string_field(invalid_unicode, "t") == "aZZ");
    constexpr auto unterminated = R"({"t":"unterminated)";
    assert(string_field(unterminated, "t") == "unterminated");
    assert(json_text::escape("C:\\a \"b\"\n") == "C:\\\\a \\\"b\\\"\\n");
}
