#ifdef NDEBUG
#undef NDEBUG
#endif

#include "json_text.hpp"

#include <cassert>

int main() {
    using json_text::string_field;
    assert(string_field(R"({"url":"https://a/b"})", "url") == "https://a/b");
    assert(string_field("{ \"url\" \r\n : \t\"x\"}", "url") == "x");
    // A value equal to the key name is skipped; the real key follows.
    assert(string_field(R"({"title":"url","url":"y"})", "url") == "y");
    assert(string_field(R"({"url":5})", "url").empty());
    assert(string_field(R"({"other":"z"})", "url").empty());
    assert(string_field(R"({"t":"a\"b\\c\/d\n"})", "t") == "a\"b\\c/d\n");
    assert(string_field(R"({"t":"\u0416\ud83d\ude00"})", "t") == "\xD0\x96\xF0\x9F\x98\x80");
    assert(string_field(R"({"t":"a\uZZ"})", "t") == "aZZ");
    assert(string_field(R"({"t":"unterminated)", "t") == "unterminated");
    assert(json_text::escape("C:\\a \"b\"\n") == "C:\\\\a \\\"b\\\"\\n");
}
