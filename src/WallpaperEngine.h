#pragma once
#include <windows.h>
#include <mfmediaengine.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <string>
#include <thread>
#include <atomic>

// Video loop sebagai wallpaper: child window nempel di belakang icon desktop
// (WorkerW), render pakai swap chain + frame-server mode via IMFMediaEngine.
class WallpaperEngine {
public:
    WallpaperEngine();
    ~WallpaperEngine();

    WallpaperEngine(const WallpaperEngine&) = delete;
    WallpaperEngine& operator=(const WallpaperEngine&) = delete;

    // Panggil sekali di awal, sebelum SetVideo()
    bool Initialize();
    bool SetVideo(const std::wstring& path);
    void Shutdown();

    void OnMetadataLoaded();
    void OnResize();
    void SetFpsLimit(int fps); // 0 = uncapped (vsync)

    void Pause();  // stop decode/render, trim RAM ke OS
    void Resume();
    bool IsPaused() const { return m_paused; }

private:
    static HWND FindWorkerW();
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    bool CreateRenderWindow();
    void UpdateVideoRect();
    bool SetupHardwareAcceleration(IMFAttributes* attributes); // GPU decode via D3D11, gagal bukan fatal
    bool CreateSwapChain();
    void RenderLoop();
    static void TrimWorkingSet();

    HWND m_hwnd = nullptr;
    IMFMediaEngine* m_engine = nullptr;
    IMFMediaEngineEx* m_engineEx = nullptr;
    IMFMediaEngineNotify* m_notify = nullptr;
    ID3D11Device* m_d3dDevice = nullptr;
    ID3D11DeviceContext* m_d3dContext = nullptr;
    IDXGISwapChain1* m_swapChain = nullptr;
    IMFDXGIDeviceManager* m_dxgiManager = nullptr;
    bool m_mfStarted = false;

    RECT m_dstRect{};
    std::atomic<int> m_fpsLimit{0};
    std::atomic<bool> m_paused{false};
    std::thread m_renderThread;
    std::atomic<bool> m_renderThreadRunning{false};
};
