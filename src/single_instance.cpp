#include "single_instance.hpp"

#include <cwctype>
#include <format>

#include "launch_inputs.hpp"

namespace {

constexpr ULONG_PTR kOpenInputs = 0x4E4F5801;  // "NOX", message version 1
constexpr ULONGLONG kStartupWaitMs = 5000;

std::wstring instance_name(const std::filesystem::path& config_dir) {
    uint64_t hash = 14695981039346656037ull;  // FNV-1a
    for (const wchar_t c : config_dir.lexically_normal().wstring()) {
        hash = (hash ^ static_cast<uint64_t>(towlower(c))) * 1099511628211ull;
    }
    return std::format(L"NoxPlayer.Instance.{:016x}", hash);
}

HWND find_published(const wchar_t* window_class, const std::wstring& name) {
    for (HWND window = nullptr;
         (window = FindWindowExW(nullptr, window, window_class, nullptr)) != nullptr;) {
        if (GetPropW(window, name.c_str())) return window;
    }
    return nullptr;
}

} // namespace

SingleInstance::SingleInstance(const std::filesystem::path& config_dir)
    : name_(instance_name(config_dir)) {}

SingleInstance::~SingleInstance() { release(); }

// True when no other process holds the name.
bool SingleInstance::claim() {
    release();
    mutex_ = CreateMutexW(nullptr, FALSE, (L"Local\\" + name_).c_str());
    return mutex_ && GetLastError() != ERROR_ALREADY_EXISTS;
}

void SingleInstance::release() {
    if (mutex_) CloseHandle(mutex_);
    mutex_ = nullptr;
}

bool SingleInstance::forward(const wchar_t* window_class, const std::vector<std::wstring>& inputs) {
    if (claim()) return false;

    std::vector<std::wstring> absolute;
    for (const auto& input : inputs) absolute.push_back(launch::absolute_input(input));
    std::wstring payload = launch::encode(absolute);
    if (payload.empty() || payload.size() > launch::kMaxPayloadChars) return false;

    // The first player may still be creating its window, or be closing.
    const ULONGLONG deadline = GetTickCount64() + kStartupWaitMs;
    HWND window = nullptr;
    while (!(window = find_published(window_class, name_))) {
        if (GetTickCount64() >= deadline) return false;
        Sleep(50);
        if (claim()) return false;
    }

    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    AllowSetForegroundWindow(process);

    COPYDATASTRUCT data{};
    data.dwData = kOpenInputs;
    data.cbData = static_cast<DWORD>(payload.size() * sizeof(wchar_t));
    data.lpData = payload.data();
    DWORD_PTR accepted = FALSE;
    return SendMessageTimeoutW(window, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data),
                               SMTO_ABORTIFHUNG, static_cast<UINT>(kStartupWaitMs), &accepted) &&
        accepted == TRUE;
}

void SingleInstance::publish(HWND window) {
    if (!mutex_) claim();
    SetPropW(window, name_.c_str(), reinterpret_cast<HANDLE>(1));
}

void SingleInstance::retract(HWND window) {
    RemovePropW(window, name_.c_str());
    release();
}

std::optional<std::vector<std::wstring>> SingleInstance::read(const COPYDATASTRUCT& data) {
    if (data.dwData != kOpenInputs || !data.lpData || data.cbData % sizeof(wchar_t)) {
        return std::nullopt;
    }
    return launch::decode({static_cast<const wchar_t*>(data.lpData), data.cbData / sizeof(wchar_t)});
}
