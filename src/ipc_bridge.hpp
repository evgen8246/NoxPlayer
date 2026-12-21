#pragma once

#include <windows.h>

#include <atomic>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <string_view>
#include <thread>

struct MediaOpenRequest {
    std::wstring url;
    std::wstring title;
    std::wstring referer;
    std::wstring origin;
    std::wstring user_agent;
    std::wstring cookie;
};

class IpcBridge {
public:
    static constexpr const wchar_t* kPipeName = L"\\\\.\\pipe\\MiniPlayerIpc";
    static constexpr const wchar_t* kNativeHostName = L"com.miniplayer.bridge";

    IpcBridge() = default;
    ~IpcBridge();

    IpcBridge(const IpcBridge&) = delete;
    IpcBridge& operator=(const IpcBridge&) = delete;

    // Режим 1: Вызывается из main.cpp при запуске `MiniPlayer.exe --native-host`
    // Читает Native Messaging JSON из stdin, пересылает в Named Pipe (запуская MiniPlayer при необходимости)
    // и возвращает код выхода процесса.
    static int run_native_host_mode();

    // Режим 2: Вызывается из main.cpp при `MiniPlayer.exe --register-browser <extension_id>`
    // Создаёт native_host.json в %APPDATA%\MiniPlayer\ и регистрирует HKCU для Chrome и Edge.
    static bool register_native_messaging_host(std::wstring_view extension_id);

    // Режим 3: Сервер Named Pipe внутри основного окна MainWindow (Single-Instance)
    void start_server(HWND target_hwnd, UINT notify_msg);
    void stop_server();

    std::optional<MediaOpenRequest> pop_pending_request();

private:
    static bool send_json_to_pipe(const std::string& utf8_json, bool launch_if_missing);
    static std::optional<MediaOpenRequest> parse_request_json(const std::string& utf8_json);

    void server_loop();

    HWND target_hwnd_ = nullptr;
    UINT notify_msg_ = 0;
    std::atomic_bool stop_{false};
    std::thread server_thread_;

    std::mutex queue_mtx_;
    std::queue<MediaOpenRequest> pending_;
};
