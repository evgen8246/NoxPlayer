#pragma once

#include <windows.h>
#include <optional>
#include <string>

namespace update_helper {
struct Result {
    std::wstring text;
    bool error;
};

struct Launch {
    HANDLE process; // Caller closes the process handle when monitoring ends.
    const wchar_t* message;
    bool error;
};

std::optional<Result> take_result();
Launch start(HWND dialog);
}
