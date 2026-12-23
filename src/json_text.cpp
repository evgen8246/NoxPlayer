#include "json_text.hpp"

#include <cstdint>

namespace {

void append_utf8_codepoint(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

bool parse_hex4(std::string_view text, size_t pos, uint32_t& value) {
    if (pos + 4 > text.size()) return false;
    value = 0;
    for (const char c : text.substr(pos, 4)) {
        uint32_t digit = 0;
        if (c >= '0' && c <= '9') digit = static_cast<uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<uint32_t>(10 + c - 'a');
        else if (c >= 'A' && c <= 'F') digit = static_cast<uint32_t>(10 + c - 'A');
        else return false;
        value = (value << 4) | digit;
    }
    return true;
}

size_t skip_space(std::string_view text, size_t pos) {
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' ||
                                 text[pos] == '\r' || text[pos] == '\n')) ++pos;
    return pos;
}

// Position just after the opening quote of the value of `key`, or npos.
size_t find_string_value(std::string_view json, std::string_view key) {
    const std::string pattern = "\"" + std::string(key) + "\"";
    for (size_t pos = json.find(pattern); pos != json.npos;
         pos = json.find(pattern, pos + pattern.size())) {
        size_t after = skip_space(json, pos + pattern.size());
        if (after >= json.size() || json[after] != ':') continue;  // A value, not a key.
        after = skip_space(json, after + 1);
        return after < json.size() && json[after] == '"' ? after + 1 : json.npos;
    }
    return json.npos;
}

// Decodes the XXXX of \uXXXX (and a following low surrogate) at `pos`.
void append_unicode_escape(std::string& out, std::string_view json, size_t& pos) {
    uint32_t cp = 0;
    if (!parse_hex4(json, pos, cp)) return;
    pos += 4;
    uint32_t low = 0;
    if (cp >= 0xD800 && cp <= 0xDBFF && pos + 6 <= json.size() &&
        json[pos] == '\\' && json[pos + 1] == 'u' &&
        parse_hex4(json, pos + 2, low) && low >= 0xDC00 && low <= 0xDFFF) {
        pos += 6;
        cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
    }
    append_utf8_codepoint(out, cp);
}

} // namespace

namespace json_text {

std::string escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"':  out += "\\\""; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string string_field(std::string_view json, std::string_view key) {
    size_t pos = find_string_value(json, key);
    if (pos == json.npos) return {};

    std::string result;
    while (pos < json.size()) {
        const char c = json[pos++];
        if (c == '"') break;
        if (c != '\\' || pos >= json.size()) {
            result.push_back(c);
            continue;
        }
        const char escaped = json[pos++];
        switch (escaped) {
            case 'n': result.push_back('\n'); break;
            case 'r': result.push_back('\r'); break;
            case 't': result.push_back('\t'); break;
            case 'u': append_unicode_escape(result, json, pos); break;
            default:  result.push_back(escaped); break;
        }
    }
    return result;
}

} // namespace json_text
