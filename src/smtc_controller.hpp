#pragma once

#include <windows.h>
#include <windows.media.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdint>
#include <string>

enum class SmtcAction : uint8_t {
    Play = 1,
    Pause,
    Stop,
    Next,
    Previous
};

class SmtcController {
public:
    SmtcController() = default;
    ~SmtcController();

    SmtcController(const SmtcController&) = delete;
    SmtcController& operator=(const SmtcController&) = delete;

    bool init(HWND hwnd, UINT msg_action, UINT msg_seek);
    void shutdown();

    void update_playback(bool has_media, bool paused, bool can_prev, bool can_next);
    void update_metadata(const std::wstring& title);
    void update_timeline(double time_pos, double duration);

private:
    HWND hwnd_ = nullptr;
    UINT msg_action_ = 0;
    UINT msg_seek_ = 0;
    bool initialized_ = false;

    Microsoft::WRL::ComPtr<ABI::Windows::Media::ISystemMediaTransportControls> smtc_;
    Microsoft::WRL::ComPtr<ABI::Windows::Media::ISystemMediaTransportControls2> smtc2_;
    EventRegistrationToken btn_token_{};
    EventRegistrationToken seek_token_{};
    bool has_btn_token_ = false;
    bool has_seek_token_ = false;

    std::wstring last_title_;
    double last_timeline_push_sec_ = -1.0;
};
