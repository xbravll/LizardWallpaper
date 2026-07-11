#include <windows.h>
#include <string>
#include "TrayApp.h"

// Paksa pakai GPU diskrit di laptop dual-GPU (Optimus/PowerXpress)
extern "C" {
    __declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR lpCmdLine, int) {
    // Single instance guard
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"LizardWallpaper_SingleInstance");
    if (mutex == nullptr || GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"LizardWallpaper sudah berjalan (cek system tray).",
                     L"LizardWallpaper", MB_ICONINFORMATION);
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        CloseHandle(mutex);
        return 1;
    }

    bool silentStart = std::wstring(lpCmdLine).find(L"--silent") != std::wstring::npos;

    TrayApp app;
    if (app.Initialize(hInstance, silentStart)) {
        app.Run();
    }

    CoUninitialize();
    CloseHandle(mutex);
    return 0;
}
