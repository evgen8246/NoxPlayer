#pragma once

#include <windows.h>
#include <windows.media.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>
#include <optional>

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
    bool initialized_ = false;

    Microsoft::WRL::ComPtr<ABI::Windows::Media::ISystemMediaTransportControls> smtc_;
    Microsoft::WRL::ComPtr<ABI::Windows::Media::ISystemMediaTransportControls2> smtc2_;
    EventRegistrationToken btn_token_{};
    EventRegistrationToken seek_token_{};
    bool has_btn_token_ = false;
    bool has_seek_token_ = false;

    struct TransportState {
        ABI::Windows::Media::MediaPlaybackStatus status;
        bool can_prev;
        bool can_next;
        bool operator==(const TransportState&) const = default;
    };
    std::optional<TransportState> last_transport_;
    std::wstring last_title_;
    double last_timeline_push_sec_ = -1.0;
    double last_timeline_duration_ = 0.0;
};
