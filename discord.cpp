#include "discord.h"
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <string>
#include <thread>
#include "logger.h"

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace Discord {
    void Open() {
        std::thread([] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            const auto code = reinterpret_cast<INT_PTR>(
                ShellExecuteW(nullptr, L"open", L"https://discord.gg/FmuA6Gy36y", nullptr, nullptr, SW_SHOWNORMAL));
            if (code <= 32) Log("[discord] browser non avviato (errore " + std::to_string(code) + ")");
            if (SUCCEEDED(com)) CoUninitialize();
        }).detach();
    }
}
