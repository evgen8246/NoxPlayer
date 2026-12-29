#include "hls_loader.hpp"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <utility>
#include <memory>
#include <string>

namespace {
using HttpHandle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;

std::string fetch_manifest(const MediaOpenRequest& request) {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
    if (!WinHttpCrackUrl(request.url.c_str(), 0, 0, &parts) ||
        (parts.nScheme != INTERNET_SCHEME_HTTP && parts.nScheme != INTERNET_SCHEME_HTTPS)) return {};
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path = parts.dwUrlPathLength ? std::wstring(parts.lpszUrlPath, parts.dwUrlPathLength) : L"/";
    if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);

    HttpHandle session(WinHttpOpen(L"NoxPlayer", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
    if (!session) return {};
    WinHttpSetTimeouts(session.get(), 2500, 2500, 2500, 2500);
    HttpHandle connection(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0), WinHttpCloseHandle);
    if (!connection) return {};
    HttpHandle http(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0), WinHttpCloseHandle);
    if (!http) return {};
    // Do not forward browser credentials to a redirected origin.
    DWORD disable = WINHTTP_DISABLE_REDIRECTS;
    WinHttpSetOption(http.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable));
    std::wstring headers;
    const auto add = [&](const wchar_t* name, const std::wstring& value) {
        if (!value.empty() && value.find_first_of(L"\r\n") == value.npos)
            headers += std::wstring(name) + L": " + value + L"\r\n";
    };
    add(L"Referer", request.referer);
    add(L"Origin", request.origin);
    add(L"Cookie", request.cookie);
    add(L"User-Agent", request.user_agent);
    if (!WinHttpSendRequest(http.get(), headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
            headers.empty() ? 0 : static_cast<DWORD>(headers.size()), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(http.get(), nullptr)) return {};
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(http.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) || status != 200) return {};

    std::string body;
    char buffer[8192];
    while (body.size() < 1024 * 1024) {
        DWORD read = 0;
        if (!WinHttpReadData(http.get(), buffer, sizeof(buffer), &read)) return {};
        if (!read) return body;
        body.append(buffer, read);
    }
    return {};
}
}

HlsLoader::~HlsLoader() { stop(); }

void HlsLoader::request(MediaOpenRequest request, std::function<void()> wake) {
    std::lock_guard lock(mutex_);
    ++generation_;
    result_.reset();
    pending_ = std::move(request);
    if (!worker_.joinable()) worker_ = std::thread(&HlsLoader::run, this, std::move(wake));
    changed_.notify_one();
}

void HlsLoader::cancel() {
    std::lock_guard lock(mutex_);
    ++generation_;
    pending_.reset();
    result_.reset();
}

void HlsLoader::stop() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        pending_.reset();
    }
    changed_.notify_one();
    if (worker_.joinable()) worker_.join();
}

std::optional<std::vector<VideoTrack>> HlsLoader::take_result() {
    std::lock_guard lock(mutex_);
    return std::exchange(result_, std::nullopt);
}

void HlsLoader::run(std::function<void()> wake) {
    for (;;) {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [this] { return stopping_ || pending_.has_value(); });
        if (stopping_) return;
        auto request = std::move(*pending_);
        pending_.reset();
        const auto generation = generation_;
        lock.unlock();
        auto tracks = parse_hls_variants(fetch_manifest(request));
        lock.lock();
        if (generation != generation_ || stopping_) continue;
        result_ = std::move(tracks);
        lock.unlock();
        wake();
    }
}
