#include "ipc_bridge.hpp"

#include <shlobj.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string wide_to_utf8(std::wstring_view w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::string json_escape(std::string_view s) {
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

bool parse_hex4(const std::string& s, size_t pos, uint32_t& value) {
    if (pos + 4 > s.size()) return false;
    value = 0;
    for (size_t i = 0; i < 4; ++i) {
        const char c = s[pos + i];
        uint32_t digit = 0;
        if (c >= '0' && c <= '9') digit = static_cast<uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<uint32_t>(10 + c - 'a');
        else if (c >= 'A' && c <= 'F') digit = static_cast<uint32_t>(10 + c - 'A');
        else return false;
        value = (value << 4) | digit;
    }
    return true;
}

// Минимальный безопасный извлекатель строкового поля из плоского JSON-объекта
std::string extract_json_string(const std::string& json, std::string_view key) {
    const std::string pattern = "\"" + std::string(key) + "\"";
    size_t search_from = 0;
    size_t value_pos = std::string::npos;

    while (search_from < json.size()) {
        size_t pos = json.find(pattern, search_from);
        if (pos == std::string::npos) return {};
        size_t after = pos + pattern.size();
        while (after < json.size() && (json[after] == ' ' || json[after] == '\t' || json[after] == '\r' || json[after] == '\n')) {
            ++after;
        }
        if (after < json.size() && json[after] == ':') {
            ++after;
            while (after < json.size() && (json[after] == ' ' || json[after] == '\t' || json[after] == '\r' || json[after] == '\n')) {
                ++after;
            }
            if (after < json.size() && json[after] == '"') {
                value_pos = after + 1;
                break;
            }
            return {};
        }
        search_from = pos + pattern.size();
    }

    if (value_pos == std::string::npos) return {};
    size_t pos = value_pos;

    std::string result;
    while (pos < json.size()) {
        const char c = json[pos++];
        if (c == '"') break;
        if (c == '\\' && pos < json.size()) {
            const char esc = json[pos++];
            switch (esc) {
                case '"':  result.push_back('"');  break;
                case '\\': result.push_back('\\'); break;
                case '/':  result.push_back('/');  break;
                case 'n':  result.push_back('\n'); break;
                case 'r':  result.push_back('\r'); break;
                case 't':  result.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (parse_hex4(json, pos, cp)) {
                        pos += 4;
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos + 6 <= json.size() &&
                            json[pos] == '\\' && json[pos + 1] == 'u') {
                            uint32_t low = 0;
                            if (parse_hex4(json, pos + 2, low) && low >= 0xDC00 && low <= 0xDFFF) {
                                pos += 6;
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                            }
                        }
                        append_utf8_codepoint(result, cp);
                    }
                    break;
                }
                default:   result.push_back(esc);  break;
            }
        } else {
            result.push_back(c);
        }
    }
    return result;
}

std::wstring get_exe_path() {
    std::wstring buf(MAX_PATH, L'\0');
    while (true) {
        const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n == 0) return {};
        if (n < buf.size() - 1) {
            buf.resize(n);
            return buf;
        }
        buf.resize(buf.size() * 2);
    }
}

std::wstring get_appdata_dir() {
    PWSTR raw = nullptr;
    std::wstring base = L".";
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &raw)) && raw) {
        base = raw;
        CoTaskMemFree(raw);
    }
    const fs::path dir = fs::path(base) / L"MiniPlayer";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir.wstring();
}

bool read_exact(HANDLE handle, void* buffer, size_t size) {
    if (!handle || handle == INVALID_HANDLE_VALUE) return false;
    auto* ptr = static_cast<uint8_t*>(buffer);
    size_t total = 0;
    while (total < size) {
        DWORD chunk = 0;
        const DWORD to_read = static_cast<DWORD>(size - total);
        if (!ReadFile(handle, ptr + total, to_read, &chunk, nullptr) || chunk == 0) {
            return false;
        }
        total += chunk;
    }
    return true;
}

bool write_exact(HANDLE handle, const void* buffer, size_t size) {
    if (!handle || handle == INVALID_HANDLE_VALUE) return false;
    const auto* ptr = static_cast<const uint8_t*>(buffer);
    size_t total = 0;
    while (total < size) {
        DWORD chunk = 0;
        const DWORD to_write = static_cast<DWORD>(size - total);
        if (!WriteFile(handle, ptr + total, to_write, &chunk, nullptr) || chunk == 0) {
            return false;
        }
        total += chunk;
    }
    return true;
}

void write_native_response(HANDLE h_out, const std::string& json) {
    const uint32_t len = static_cast<uint32_t>(json.size());
    write_exact(h_out, &len, sizeof(len));
    write_exact(h_out, json.data(), json.size());
}

bool set_hkcu_default_string(const wchar_t* subkey, const std::wstring& value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    const LONG rc = RegSetValueExW(key, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}

} // namespace

IpcBridge::~IpcBridge() {
    stop_server();
}

int IpcBridge::run_native_host_mode() {
    HANDLE h_in = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE h_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!h_in || h_in == INVALID_HANDLE_VALUE || !h_out || h_out == INVALID_HANDLE_VALUE) {
        return 1;
    }

    uint32_t len = 0;
    if (!read_exact(h_in, &len, sizeof(len)) || len == 0 || len > 1024 * 1024) {
        write_native_response(h_out, R"({"ok":false,"error":"invalid_length"})");
        return 1;
    }

    std::string payload(len, '\0');
    if (!read_exact(h_in, payload.data(), len)) {
        write_native_response(h_out, R"({"ok":false,"error":"incomplete_read"})");
        return 1;
    }

    if (send_json_to_pipe(payload, true)) {
        write_native_response(h_out, R"({"ok":true})");
        return 0;
    }

    write_native_response(h_out, R"({"ok":false,"error":"pipe_connect_failed"})");
    return 1;
}

bool IpcBridge::send_json_to_pipe(const std::string& utf8_json, bool launch_if_missing) {
    auto try_open = []() -> HANDLE {
        return CreateFileW(kPipeName, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    };

    HANDLE pipe = try_open();
    if (pipe == INVALID_HANDLE_VALUE && launch_if_missing) {
        // Запускаем основной экземпляр MiniPlayer.exe и ждём поднятия пайпа до 3 сек
        const std::wstring exe = get_exe_path();
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }

        for (int attempt = 0; attempt < 30; ++attempt) {
            Sleep(100);
            if (WaitNamedPipeW(kPipeName, 100)) {
                pipe = try_open();
                if (pipe != INVALID_HANDLE_VALUE) break;
            }
        }
    }

    if (pipe == INVALID_HANDLE_VALUE) return false;

    const uint32_t len = static_cast<uint32_t>(utf8_json.size());
    DWORD written = 0;
    const BOOL ok1 = WriteFile(pipe, &len, sizeof(len), &written, nullptr);
    const BOOL ok2 = ok1 && WriteFile(pipe, utf8_json.data(), len, &written, nullptr);
    FlushFileBuffers(pipe);
    CloseHandle(pipe);
    return ok1 && ok2;
}

bool IpcBridge::register_native_messaging_host(std::wstring_view extension_id) {
    if (extension_id.empty()) return false;

    const fs::path app_dir(get_appdata_dir());
    const fs::path manifest_path = app_dir / L"native_host.json";
    const fs::path bat_path = app_dir / L"native_host.bat";

    // Chrome/Edge Native Messaging запускает файл без аргументов, поэтому создаём мини-обёртку .bat
    {
        std::ofstream bat(bat_path, std::ios::binary | std::ios::trunc);
        if (!bat.is_open()) return false;
        bat << "@echo off\r\n"
            << "chcp 65001 >nul\r\n"
            << "\"" << wide_to_utf8(get_exe_path()) << "\" --native-host\r\n";
    }

    {
        std::ofstream mf(manifest_path, std::ios::binary | std::ios::trunc);
        if (!mf.is_open()) return false;
        mf << "{\n"
           << "  \"name\": \"" << wide_to_utf8(kNativeHostName) << "\",\n"
           << "  \"description\": \"MiniPlayer Native Messaging Bridge\",\n"
           << "  \"path\": \"" << json_escape(wide_to_utf8(bat_path.wstring())) << "\",\n"
           << "  \"type\": \"stdio\",\n"
           << "  \"allowed_origins\": [\n"
           << "    \"chrome-extension://" << json_escape(wide_to_utf8(extension_id)) << "/\"\n"
           << "  ]\n"
           << "}\n";
    }

    const std::wstring mf_str = manifest_path.wstring();
    const bool ok_chrome = set_hkcu_default_string(
        L"Software\\Google\\Chrome\\NativeMessagingHosts\\com.miniplayer.bridge", mf_str);
    const bool ok_edge = set_hkcu_default_string(
        L"Software\\Microsoft\\Edge\\NativeMessagingHosts\\com.miniplayer.bridge", mf_str);
    return ok_chrome || ok_edge;
}

std::optional<MediaOpenRequest> IpcBridge::parse_request_json(const std::string& utf8_json) {
    const std::string url = extract_json_string(utf8_json, "url");
    if (url.empty()) return std::nullopt;

    MediaOpenRequest req;
    req.url        = utf8_to_wide(url);
    req.title      = utf8_to_wide(extract_json_string(utf8_json, "title"));
    req.referer    = utf8_to_wide(extract_json_string(utf8_json, "referer"));
    req.origin     = utf8_to_wide(extract_json_string(utf8_json, "origin"));
    req.user_agent = utf8_to_wide(extract_json_string(utf8_json, "user_agent"));
    req.cookie     = utf8_to_wide(extract_json_string(utf8_json, "cookie"));
    return req;
}

void IpcBridge::start_server(HWND target_hwnd, UINT notify_msg) {
    stop_server();
    target_hwnd_ = target_hwnd;
    notify_msg_ = notify_msg;
    stop_.store(false, std::memory_order_release);
    server_thread_ = std::thread([this]() { server_loop(); });
}

void IpcBridge::stop_server() {
    if (!server_thread_.joinable()) return;
    stop_.store(true, std::memory_order_release);
    // Разблокируем ConnectNamedPipe фиктивным подключением
    HANDLE wake = CreateFileW(kPipeName, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (wake != INVALID_HANDLE_VALUE) {
        CloseHandle(wake);
    }
    server_thread_.join();
    target_hwnd_ = nullptr;
}

std::optional<MediaOpenRequest> IpcBridge::pop_pending_request() {
    std::lock_guard lock(queue_mtx_);
    if (pending_.empty()) return std::nullopt;
    MediaOpenRequest req = std::move(pending_.front());
    pending_.pop();
    return req;
}

void IpcBridge::server_loop() {
    while (!stop_.load(std::memory_order_acquire)) {
        HANDLE pipe = CreateNamedPipeW(
            kPipeName,
            PIPE_ACCESS_INBOUND,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            1,
            0,
            64 * 1024,
            0,
            nullptr
        );
        if (pipe == INVALID_HANDLE_VALUE) {
            Sleep(200);
            continue;
        }

        // A fast close may precede pipe creation, so the wake-up can miss it.
        if (stop_.load(std::memory_order_acquire)) {
            CloseHandle(pipe);
            break;
        }
        const BOOL connected = ConnectNamedPipe(pipe, nullptr) || (GetLastError() == ERROR_PIPE_CONNECTED);
        if (connected && !stop_.load(std::memory_order_acquire)) {
            uint32_t len = 0;
            DWORD bytes_read = 0;
            if (ReadFile(pipe, &len, sizeof(len), &bytes_read, nullptr) &&
                bytes_read == sizeof(len) && len > 0 && len <= 1024 * 1024) {
                std::string json(len, '\0');
                size_t total = 0;
                while (total < len) {
                    DWORD chunk = 0;
                    if (!ReadFile(pipe, json.data() + total, static_cast<DWORD>(len - total), &chunk, nullptr) || chunk == 0) {
                        break;
                    }
                    total += chunk;
                }
                if (total == len) {
                    if (auto req = parse_request_json(json)) {
                        {
                            std::lock_guard lock(queue_mtx_);
                            pending_.push(std::move(*req));
                        }
                        if (target_hwnd_) {
                            PostMessageW(target_hwnd_, notify_msg_, 0, 0);
                        }
                    }
                }
            }
        }

        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}
