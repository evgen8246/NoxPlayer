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

    explicit IpcBridge(std::wstring_view server_pipe = kPipeName) : server_pipe_(server_pipe) {}
    ~IpcBridge();

    IpcBridge(const IpcBridge&) = delete;
    IpcBridge& operator=(const IpcBridge&) = delete;

    // Режим 1: Вызывается из main.cpp при запуске `NoxPlayer.exe --native-host`
    // Читает Native Messaging JSON из stdin, пересылает в Named Pipe (запуская NoxPlayer при необходимости)
    // и возвращает код выхода процесса.
    static int run_native_host_mode();

    // Режим 2: Сервер Named Pipe внутри основного окна MainWindow (Single-Instance)
    void start_server(HWND target_hwnd, UINT notify_msg);
    void request_stop();
    void stop_server();

    std::optional<MediaOpenRequest> take_latest_request();
    void complete_request(uint64_t id, bool playing);

private:
    static std::string send_json_to_pipe(const std::string& utf8_json);

    void server_loop();
    void serve_client(HANDLE pipe, HANDLE io_done);


    const std::wstring server_pipe_;
    HWND target_hwnd_ = nullptr;
    UINT notify_msg_ = 0;
    HANDLE stop_event_ = nullptr;  // Manual reset; interrupts every server wait.
    std::thread server_thread_;

    std::mutex pending_mutex_;
    std::optional<MediaOpenRequest> pending_;
    HANDLE confirmation_event_ = nullptr;
    uint64_t next_confirmation_id_ = 0;
    uint64_t waiting_id_ = 0;
    bool playing_ = false;
};
