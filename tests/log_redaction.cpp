#ifdef NDEBUG
#undef NDEBUG
#endif

#include "log_redaction.hpp"

#include <cassert>

int main() {
    const auto text = redact_log_urls(
        "HTTP error 404 for 'https://user:password@cdn.example:443/private/token.m3u8?key=secret#frag' "
        "and http://example.org/video?token=hidden");
    assert(text.find("404") != text.npos);
    assert(text.find("cdn.example:443") != text.npos);
    for (const auto* secret : {"user", "password", "private", "secret", "frag", "hidden", "token"})
        assert(text.find(secret) == text.npos);
    assert(redact_log_urls("rtsp://name:pass@camera/live?secret=1").find("pass") == std::string::npos);
    assert(redact_log_urls("decoder failed") == "decoder failed");
}
