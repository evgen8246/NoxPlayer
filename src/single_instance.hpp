#pragma once

#include <windows.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Routes files opened from Explorer to the running player. Players are "the
// same" when they share a settings folder, so isolated test runs stay apart.
class SingleInstance {
public:
    explicit SingleInstance(const std::filesystem::path& config_dir);
    ~SingleInstance();

    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;

    // True when a running player accepted the inputs. False means this process
    // must open them itself (it is first, or the other one did not answer).
    bool forward(const wchar_t* window_class, const std::vector<std::wstring>& inputs);

    // The window starts and stops accepting forwarded inputs.
    void publish(HWND window);
    void retract(HWND window);

    // Decodes a WM_COPYDATA message produced by forward().
    static std::optional<std::vector<std::wstring>> read(const COPYDATASTRUCT& data);

private:
    bool claim();
    void release();

    std::wstring name_;
    HANDLE mutex_ = nullptr;
};
