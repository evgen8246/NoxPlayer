#include "smtc_controller.hpp"

#include <roapi.h>
#include <systemmediatransportcontrolsinterop.h>
#include <winstring.h>
#include <wrl/event.h>
#include <wrl/wrappers/corewrappers.h>

#include <algorithm>
#include <cmath>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HString;
using Microsoft::WRL::Wrappers::HStringReference;

namespace WMedia = ABI::Windows::Media;
namespace WFound = ABI::Windows::Foundation;

namespace {

using ButtonPressedHandler = WFound::ITypedEventHandler<
    WMedia::SystemMediaTransportControls*,
    WMedia::SystemMediaTransportControlsButtonPressedEventArgs*>;

using PositionChangeHandler = WFound::ITypedEventHandler<
    WMedia::SystemMediaTransportControls*,
    WMedia::PlaybackPositionChangeRequestedEventArgs*>;

constexpr int64_t kTicksPerSecond = 10'000'000;

} // namespace

SmtcController::~SmtcController() {
    shutdown();
}

bool SmtcController::init(HWND hwnd, UINT msg_action, UINT msg_seek) {
    shutdown();

    ComPtr<ISystemMediaTransportControlsInterop> interop;
    const HStringReference class_id(RuntimeClass_Windows_Media_SystemMediaTransportControls);
    HRESULT hr = RoGetActivationFactory(class_id.Get(), IID_PPV_ARGS(&interop));
    if (FAILED(hr) || !interop) {
        return false;
    }

    hr = interop->GetForWindow(hwnd, IID_PPV_ARGS(&smtc_));
    if (FAILED(hr) || !smtc_) {
        return false;
    }

    smtc_.As(&smtc2_);

    smtc_->put_IsEnabled(TRUE);
    smtc_->put_IsPlayEnabled(TRUE);
    smtc_->put_IsPauseEnabled(TRUE);
    smtc_->put_IsStopEnabled(TRUE);
    smtc_->put_IsNextEnabled(FALSE);
    smtc_->put_IsPreviousEnabled(FALSE);
    smtc_->put_PlaybackStatus(WMedia::MediaPlaybackStatus_Stopped);

    auto btn_cb = Callback<ButtonPressedHandler>(
        [hwnd, msg_action](WMedia::ISystemMediaTransportControls*,
               WMedia::ISystemMediaTransportControlsButtonPressedEventArgs* args) -> HRESULT {
            if (!args) return S_OK;
            WMedia::SystemMediaTransportControlsButton btn{};
            if (FAILED(args->get_Button(&btn))) return S_OK;

            SmtcAction act{};
            switch (btn) {
                case WMedia::SystemMediaTransportControlsButton_Play:     act = SmtcAction::Play; break;
                case WMedia::SystemMediaTransportControlsButton_Pause:    act = SmtcAction::Pause; break;
                case WMedia::SystemMediaTransportControlsButton_Stop:     act = SmtcAction::Stop; break;
                case WMedia::SystemMediaTransportControlsButton_Next:     act = SmtcAction::Next; break;
                case WMedia::SystemMediaTransportControlsButton_Previous: act = SmtcAction::Previous; break;
                default: return S_OK;
            }
            PostMessageW(hwnd, msg_action, static_cast<WPARAM>(act), 0);
            return S_OK;
        });

    if (SUCCEEDED(smtc_->add_ButtonPressed(btn_cb.Get(), &btn_token_))) {
        has_btn_token_ = true;
    }

    if (smtc2_) {
        auto seek_cb = Callback<PositionChangeHandler>(
            [hwnd, msg_seek](WMedia::ISystemMediaTransportControls*,
                   WMedia::IPlaybackPositionChangeRequestedEventArgs* args) -> HRESULT {
                if (!args) return S_OK;
                WFound::TimeSpan pos{};
                if (FAILED(args->get_RequestedPlaybackPosition(&pos))) return S_OK;
                const int64_t ms = std::max<int64_t>(0, pos.Duration / 10'000);
                PostMessageW(hwnd, msg_seek, static_cast<WPARAM>(ms), 0);
                return S_OK;
            });

        if (SUCCEEDED(smtc2_->add_PlaybackPositionChangeRequested(seek_cb.Get(), &seek_token_))) {
            has_seek_token_ = true;
        }
    }

    initialized_ = true;
    return true;
}

void SmtcController::shutdown() {
    if (smtc_) {
        if (has_btn_token_) {
            smtc_->remove_ButtonPressed(btn_token_);
            has_btn_token_ = false;
        }
        if (smtc2_ && has_seek_token_) {
            smtc2_->remove_PlaybackPositionChangeRequested(seek_token_);
            has_seek_token_ = false;
        }
        smtc_->put_IsEnabled(FALSE);
    }
    smtc2_.Reset();
    smtc_.Reset();
    initialized_ = false;
    last_transport_.reset();
    last_title_.clear();
    last_timeline_push_sec_ = -1.0;
    last_timeline_duration_ = 0.0;
}

void SmtcController::update_playback(bool has_media, bool paused, bool can_prev, bool can_next) {
    if (!initialized_ || !smtc_) return;

    WMedia::MediaPlaybackStatus status = WMedia::MediaPlaybackStatus_Stopped;
    if (has_media) {
        status = paused ? WMedia::MediaPlaybackStatus_Paused : WMedia::MediaPlaybackStatus_Playing;
    }
    const TransportState next{status, can_prev, can_next};
    if (last_transport_ == next) return;
    const auto prev_result = smtc_->put_IsPreviousEnabled(can_prev ? TRUE : FALSE);
    const auto next_result = smtc_->put_IsNextEnabled(can_next ? TRUE : FALSE);
    const auto status_result = smtc_->put_PlaybackStatus(status);
    if (SUCCEEDED(prev_result) && SUCCEEDED(next_result) && SUCCEEDED(status_result)) {
        last_transport_ = next;
    } else {
        last_transport_.reset();
    }
}

void SmtcController::update_metadata(const std::wstring& title) {
    if (!initialized_ || !smtc_ || title == last_title_) return;
    last_title_ = title;

    ComPtr<WMedia::ISystemMediaTransportControlsDisplayUpdater> updater;
    if (FAILED(smtc_->get_DisplayUpdater(&updater)) || !updater) return;

    updater->put_Type(WMedia::MediaPlaybackType_Video);

    ComPtr<WMedia::IVideoDisplayProperties> video_props;
    if (SUCCEEDED(updater->get_VideoProperties(&video_props)) && video_props) {
        HString hs_title;
        if (SUCCEEDED(hs_title.Set(title.c_str()))) {
            video_props->put_Title(hs_title.Get());
        }
    }
    updater->Update();
}

void SmtcController::update_timeline(double time_pos, double duration) {
    if (!initialized_ || !smtc2_) return;
    if (!std::isfinite(duration) || duration <= 0.0) {
        last_timeline_push_sec_ = -1.0;
        last_timeline_duration_ = 0.0;
        return;
    }

    const double clamped_pos = std::clamp(std::isfinite(time_pos) ? time_pos : 0.0, 0.0, duration);
    if (last_timeline_push_sec_ >= 0.0 && duration == last_timeline_duration_ &&
        std::abs(clamped_pos - last_timeline_push_sec_) < 1.0) {
        return;
    }
    ComPtr<WMedia::ISystemMediaTransportControlsTimelineProperties> props;
    const HStringReference cls(RuntimeClass_Windows_Media_SystemMediaTransportControlsTimelineProperties);
    ComPtr<IInspectable> instance;
    if (FAILED(RoActivateInstance(cls.Get(), &instance)) || !instance || FAILED(instance.As(&props))) {
        return;
    }

    WFound::TimeSpan zero{0};
    WFound::TimeSpan end{static_cast<int64_t>(duration * kTicksPerSecond)};
    WFound::TimeSpan pos{static_cast<int64_t>(clamped_pos * kTicksPerSecond)};

    props->put_StartTime(zero);
    props->put_MinSeekTime(zero);
    props->put_EndTime(end);
    props->put_MaxSeekTime(end);
    props->put_Position(pos);

    if (SUCCEEDED(smtc2_->UpdateTimelineProperties(props.Get()))) {
        last_timeline_push_sec_ = clamped_pos;
        last_timeline_duration_ = duration;
    }
}
