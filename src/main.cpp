#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "browser_registration.hpp"
#include "ipc_bridge.hpp"
#include "main_window.hpp"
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
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == L"--native-host") {
            exit_code = IpcBridge::run_native_host_mode();
            handled_cli_mode = true;
            break;
        }
        if (args[i] == L"--register-browser" && i + 1 < args.size()) {
            exit_code = register_browser_host(args[i + 1]) ? 0 : 1;
            handled_cli_mode = true;
            break;
        }
    }

    if (!handled_cli_mode) {
        MainWindow window;
        if (!window.create(hInstance, nCmdShow)) {
            exit_code = 1;
        } else {
            if (!args.empty()) {
                window.open_files(args);
            }
            exit_code = window.run_message_loop();
        }
    }

    if (SUCCEEDED(com_hr)) {
        CoUninitialize();
    }
    return exit_code;
}
