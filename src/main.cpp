#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <string>
#include <string_view>
#include <vector>

#include "app_config.hpp"
#include "browser_registration.hpp"
#include "ipc_bridge.hpp"
#include "main_window.hpp"
#include "single_instance.hpp"
#include "startup_clock.hpp"

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int nCmdShow) {
    startup_ms();
    const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    int argc = 0;
    std::vector<std::wstring> args;
    if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i < argc; ++i) {
            if (argv[i] && argv[i][0] != L'\0') {
                args.emplace_back(argv[i]);
            }
        }
        LocalFree(argv);
    }

    int exit_code = 0;
    bool handled_cli_mode = false;
    // Chrome starts a native host with its extension origin as the first argument.
    constexpr std::wstring_view extension_scheme = L"chrome-extension://";
    if (!args.empty()) {
        const std::wstring_view origin = args.front();
        if (origin.starts_with(extension_scheme) && origin.ends_with(L'/') &&
            origin.size() == extension_scheme.size() + 33 &&
            is_browser_extension_id(origin.substr(extension_scheme.size(), 32))) {
            exit_code = IpcBridge::run_native_host_mode();
            handled_cli_mode = true;
        }
    }

    for (size_t i = 0; !handled_cli_mode && i < args.size(); ++i) {
        if (args[i] == L"--native-host") {
            exit_code = IpcBridge::run_native_host_mode();
            handled_cli_mode = true;
            break;
        }
        if ((args[i] == L"--register-browser" || args[i] == L"--register-chrome-store") && i + 1 < args.size()) {
            exit_code = register_browser_host(args[i + 1], args[i] == L"--register-chrome-store") ? 0 : 1;
            handled_cli_mode = true;
            break;
        }
    }

    if (!handled_cli_mode) {
        SingleInstance instance(AppConfig::config_dir());
        // Opening files reuses a running player. A bare launch opens a window.
        if (args.empty() || !instance.forward(MainWindow::kClassName, args)) {
            MainWindow window(instance);
            if (!window.create(hInstance, nCmdShow)) {
                exit_code = 1;
            } else {
                if (!args.empty()) {
                    window.open_launch_inputs(args);
                }
                exit_code = window.run_message_loop();
            }
        }
    }

    if (SUCCEEDED(com_hr)) {
        CoUninitialize();
    }
    return exit_code;
}
