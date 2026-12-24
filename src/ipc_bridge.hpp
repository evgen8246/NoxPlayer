#pragma once

#include <windows.h>

#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include "media_request.hpp"

class IpcBridge {
public:
    static constexpr const wchar_t* kPipeName = L"\\\\.\\pipe\\MiniPlayerIpc";

    IpcBridge() = default;
    ~IpcBridge();

    IpcBridge(const IpcBridge&) = delete;
    IpcBridge& operator=(const IpcBridge&) = delete;

    // Режим 1: Вызывается из main.cpp при запуске `NoxPlayer.exe --native-host`
    // Читает Native Messaging JSON из stdin, пересылает в Named Pipe (запуская NoxPlayer при необходимости)
    // и возвращает код выхода процесса.
    static int run_native_host_mode();

    // Режим 2: Сервер Named Pipe внутри основного окна MainWindow (Single-Instance)
    void start_server(HWND target_hwnd, UINT notify_msg);
    void stop_server();

    std::optional<MediaOpenRequest> take_latest_request();

private:
    static bool send_json_to_pipe(const std::string& utf8_json, bool launch_if_missing);

    void server_loop();
    void serve_client(HANDLE pipe, HANDLE io_done);
    void accept_request(const std::string& json);

    HWND target_hwnd_ = nullptr;
    UINT notify_msg_ = 0;
    HANDLE stop_event_ = nullptr;  // Manual reset; interrupts every server wait.
    std::thread server_thread_;

    std::mutex pending_mutex_;
    std::optional<MediaOpenRequest> pending_;
};
