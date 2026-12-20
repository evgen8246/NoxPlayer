#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "main_window.hpp"

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int nCmdShow) {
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
    {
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
