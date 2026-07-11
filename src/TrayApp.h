#pragma once
#include <windows.h>
#include "WallpaperEngine.h"

// GUI app ini cuma icon system tray + menu klik-kanan
class TrayApp {
public:
    bool Initialize(HINSTANCE hInstance, bool silentStart);
    void Run();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void ShowContextMenu(HWND hwnd);
    void OnChooseVideo(HWND hwnd);
    void OnToggleAutostart();
    void OnSetFpsLimit(int fps);
    void OnExit(HWND hwnd);
    void ShowFirstRunBalloon();
    void CheckOcclusion(); // pause wallpaper kalau ketutup window fullscreen

    HWND m_hwnd = nullptr;
    NOTIFYICONDATAW m_nid{};
    WallpaperEngine m_engine;
    bool m_silentStart = false;
    int m_fpsLimit = 0;
};
