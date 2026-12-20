#pragma once

#include <windows.h>
#include <shobjidl.h>
#include <wrl/client.h>

class TaskbarProgress {
public:
    TaskbarProgress() = default;
    ~TaskbarProgress();

    TaskbarProgress(const TaskbarProgress&) = delete;
    TaskbarProgress& operator=(const TaskbarProgress&) = delete;

    void init(HWND hwnd);
    void on_taskbar_created();
    void shutdown();

    void update(bool has_media, bool paused, double time_pos, double duration);
    UINT taskbar_created_msg() const { return taskbar_created_msg_; }

private:
    void ensure_interface();

    HWND hwnd_ = nullptr;
    UINT taskbar_created_msg_ = 0;
    Microsoft::WRL::ComPtr<ITaskbarList3> taskbar_;
    TBPFLAG last_state_ = TBPF_NOPROGRESS;
    ULONGLONG last_completed_ = 0;
    ULONGLONG last_total_ = 0;
};
