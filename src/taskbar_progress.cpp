#include "taskbar_progress.hpp"

#include <algorithm>
#include <cmath>

TaskbarProgress::~TaskbarProgress() {
    shutdown();
}

void TaskbarProgress::init(HWND hwnd) {
    hwnd_ = hwnd;
    if (taskbar_created_msg_ == 0) {
        taskbar_created_msg_ = RegisterWindowMessageW(L"TaskbarButtonCreated");
    }
    ensure_interface();
}

void TaskbarProgress::on_taskbar_created() {
    taskbar_.Reset();
    last_state_ = TBPF_NOPROGRESS;
    last_completed_ = 0;
    last_total_ = 0;
    ensure_interface();
}

void TaskbarProgress::ensure_interface() {
    if (!hwnd_ || taskbar_) return;
    Microsoft::WRL::ComPtr<ITaskbarList3> tb;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tb))) && tb) {
        if (SUCCEEDED(tb->HrInit())) {
            taskbar_ = std::move(tb);
        }
    }
}

void TaskbarProgress::shutdown() {
    if (taskbar_ && hwnd_) {
        taskbar_->SetProgressState(hwnd_, TBPF_NOPROGRESS);
    }
    taskbar_.Reset();
    hwnd_ = nullptr;
}

void TaskbarProgress::update(bool has_media, bool paused, double time_pos, double duration) {
    if (!hwnd_) return;
    if (!taskbar_) ensure_interface();
    if (!taskbar_) return;

    if (!has_media || !std::isfinite(duration) || duration <= 0.0) {
        if (last_state_ != TBPF_NOPROGRESS) {
            if (SUCCEEDED(taskbar_->SetProgressState(hwnd_, TBPF_NOPROGRESS))) {
                last_state_ = TBPF_NOPROGRESS;
                last_completed_ = 0;
                last_total_ = 0;
            }
        }
        return;
    }

    const TBPFLAG next_state = paused ? TBPF_PAUSED : TBPF_NORMAL;
    const double clamped_pos = std::clamp(std::isfinite(time_pos) ? time_pos : 0.0, 0.0, duration);
    const ULONGLONG total_ms = std::max<ULONGLONG>(1, static_cast<ULONGLONG>(std::llround(duration * 1000.0)));
    const ULONGLONG pos_ms = std::min<ULONGLONG>(total_ms, static_cast<ULONGLONG>(std::llround(clamped_pos * 1000.0)));

    if (next_state != last_state_ && SUCCEEDED(taskbar_->SetProgressState(hwnd_, next_state))) {
        last_state_ = next_state;
    }

    if ((pos_ms != last_completed_ || total_ms != last_total_) &&
        SUCCEEDED(taskbar_->SetProgressValue(hwnd_, pos_ms, total_ms))) {
        last_completed_ = pos_ms;
        last_total_ = total_ms;
    }
}
