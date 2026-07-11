#include "WallpaperEngine.h"
#include "Config.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <shlwapi.h>
#include <processthreadsapi.h>
#include <dxgi1_2.h>
#include <fstream>
#include <cstdio>

namespace {

const wchar_t* kWindowClassName = L"LizardWallpaperRenderWindow";

// Implementasi minimal IMFMediaEngineNotify
class EngineNotify : public IMFMediaEngineNotify {
public:
    explicit EngineNotify(WallpaperEngine* owner) : m_owner(owner) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == __uuidof(IMFMediaEngineNotify)) {
            *ppv = static_cast<IMFMediaEngineNotify*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_refCount); }
    STDMETHODIMP_(ULONG) Release() override {
        ULONG count = InterlockedDecrement(&m_refCount);
        if (count == 0) delete this;
        return count;
    }

    STDMETHODIMP EventNotify(DWORD event, DWORD_PTR /*param1*/, DWORD /*param2*/) override {
        switch (event) {
            case MF_MEDIA_ENGINE_EVENT_LOADEDMETADATA:
                if (m_owner) m_owner->OnMetadataLoaded();
                break;
            default:
                break;
        }
        return S_OK;
    }

private:
    WallpaperEngine* m_owner;
    ULONG m_refCount = 1;
};

// Cari HWND WorkerW di belakang icon desktop (SHELLDLL_DefView)
struct FindWorkerWContext {
    HWND result = nullptr;
};

BOOL CALLBACK EnumWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<FindWorkerWContext*>(lParam);

    HWND shellView = FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr);
    if (shellView != nullptr) {
        HWND worker = FindWindowExW(nullptr, hwnd, L"WorkerW", nullptr);
        if (worker != nullptr) {
            ctx->result = worker;
            return FALSE; // stop enumerating
        }
    }
    return TRUE;
}

// Log ke %APPDATA%\LizardWallpaper\debug.log
void AppendDebugLog(const std::wstring& line) {
    std::wstring dir = Config::GetAppDataDir();
    if (dir.empty()) return;
    CreateDirectoryW(dir.c_str(), nullptr); // no-op kalau sudah ada

    std::wstring path = dir + L"\\debug.log";
    std::wofstream file(path.c_str(), std::ios::app);
    if (!file.is_open()) return;
    file << line << L"\n";
}

} // namespace

WallpaperEngine::WallpaperEngine() = default;

WallpaperEngine::~WallpaperEngine() {
    Shutdown();
}

HWND WallpaperEngine::FindWorkerW() {
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (progman == nullptr) return nullptr;

    SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, nullptr);

    FindWorkerWContext ctx;
    EnumWindows(EnumWindowsProc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.result;
}

LRESULT CALLBACK WallpaperEngine::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_SIZE) {
        auto* self = reinterpret_cast<WallpaperEngine*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self) self->OnResize();
        return 0;
    }
    if (msg == WM_ERASEBKGND) {
        return 1; // MF yang gambar; hindari flicker dari background erase default.
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool WallpaperEngine::CreateRenderWindow() {
    HWND workerW = FindWorkerW();
    if (workerW == nullptr) {
        return false; // Windows versi/skin tertentu bisa gagal di sini; caller tampilkan pesan.
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kWindowClassName;
    wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassExW(&wc); // aman dipanggil ulang; kegagalan berarti sudah terdaftar

    int width = GetSystemMetrics(SM_CXSCREEN);
    int height = GetSystemMetrics(SM_CYSCREEN);

    m_hwnd = CreateWindowExW(
        0, kWindowClassName, L"", WS_CHILD | WS_VISIBLE,
        0, 0, width, height,
        workerW, nullptr, GetModuleHandleW(nullptr), nullptr);

    if (m_hwnd == nullptr) return false;

    SetWindowLongPtrW(m_hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    return true;
}

bool WallpaperEngine::SetupHardwareAcceleration(IMFAttributes* attributes) {
    IDXGIFactory1* dxgiFactory = nullptr;
    IDXGIAdapter1* bestAdapter = nullptr;
    SIZE_T bestMemory = 0;

    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&dxgiFactory)))) {
        IDXGIAdapter1* adapter = nullptr;
        for (UINT i = 0; dxgiFactory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 desc;
            adapter->GetDesc1(&desc);
            if (!(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && desc.DedicatedVideoMemory > bestMemory) {
                if (bestAdapter) bestAdapter->Release();
                bestAdapter = adapter;
                bestMemory = desc.DedicatedVideoMemory;
            } else {
                adapter->Release();
            }
        }
        dxgiFactory->Release();
    }

    D3D_FEATURE_LEVEL featureLevels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
    };

    HRESULT hr = D3D11CreateDevice(
        bestAdapter, bestAdapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT,
        featureLevels, ARRAYSIZE(featureLevels), D3D11_SDK_VERSION,
        &m_d3dDevice, nullptr, &m_d3dContext);

    if (bestAdapter) bestAdapter->Release();
    if (FAILED(hr)) return false;

    // Media Foundation mengakses device ini dari thread decode-nya sendiri;
    // tanpa multithread protection ini bisa crash/corrupt secara diam-diam.
    ID3D10Multithread* multithread = nullptr;
    if (SUCCEEDED(m_d3dDevice->QueryInterface(IID_PPV_ARGS(&multithread)))) {
        multithread->SetMultithreadProtected(TRUE);
        multithread->Release();
    }

    UINT resetToken = 0;
    hr = MFCreateDXGIDeviceManager(&resetToken, &m_dxgiManager);
    if (FAILED(hr)) return false;

    hr = m_dxgiManager->ResetDevice(m_d3dDevice, resetToken);
    if (FAILED(hr)) return false;

    hr = attributes->SetUnknown(MF_MEDIA_ENGINE_DXGI_MANAGER, m_dxgiManager);
    return SUCCEEDED(hr);
}

bool WallpaperEngine::CreateSwapChain() {
    IDXGIDevice* dxgiDevice = nullptr;
    if (FAILED(m_d3dDevice->QueryInterface(IID_PPV_ARGS(&dxgiDevice)))) return false;

    IDXGIAdapter* adapter = nullptr;
    dxgiDevice->GetAdapter(&adapter);
    dxgiDevice->Release();
    if (adapter == nullptr) return false;

    IDXGIFactory2* factory = nullptr;
    adapter->GetParent(IID_PPV_ARGS(&factory));
    adapter->Release();
    if (factory == nullptr) return false;

    RECT rc;
    GetClientRect(m_hwnd, &rc);

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = rc.right - rc.left;
    desc.Height = rc.bottom - rc.top;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    HRESULT hr = factory->CreateSwapChainForHwnd(
        m_d3dDevice, m_hwnd, &desc, nullptr, nullptr, &m_swapChain);
    factory->Release();
    return SUCCEEDED(hr);
}

bool WallpaperEngine::Initialize() {
    // Opt-out EcoQoS/Efficiency Mode — window ini gak pernah foreground
    PROCESS_POWER_THROTTLING_STATE pts{};
    pts.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    pts.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    pts.StateMask = 0; // 0 = matikan throttling utk mask ini
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &pts, sizeof(pts));

    HRESULT hr = MFStartup(MF_VERSION);
    if (FAILED(hr)) return false;
    m_mfStarted = true;

    if (!CreateRenderWindow()) return false;

    IMFAttributes* attributes = nullptr;
    hr = MFCreateAttributes(&attributes, 4);
    if (FAILED(hr)) return false;

    m_notify = new EngineNotify(this);
    attributes->SetUnknown(MF_MEDIA_ENGINE_CALLBACK, m_notify);
    // MF_MEDIA_ENGINE_PLAYBACK_HWND sengaja tidak diset — biar frame-server mode,
    // render loop sendiri lewat TransferVideoFrame(), gak kena throttle DWM.

    bool hwAccelOk = SetupHardwareAcceleration(attributes);
    AppendDebugLog(hwAccelOk
        ? L"[Init] Hardware D3D11 decode: OK"
        : L"[Init] Hardware D3D11 decode: GAGAL setup, MF pakai device default");

    IMFMediaEngineClassFactory* factory = nullptr;
    hr = CoCreateInstance(CLSID_MFMediaEngineClassFactory, nullptr, CLSCTX_ALL,
                           IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr)) {
        hr = factory->CreateInstance(0, attributes, &m_engine);
        factory->Release();
    }

    attributes->Release();
    if (FAILED(hr) || m_engine == nullptr) return false;

    hr = m_engine->QueryInterface(IID_PPV_ARGS(&m_engineEx));
    if (FAILED(hr) || m_engineEx == nullptr) return false;

    if (m_d3dDevice == nullptr || !CreateSwapChain()) return false;

    m_renderThreadRunning = true;
    m_renderThread = std::thread(&WallpaperEngine::RenderLoop, this);

    return true;
}

bool WallpaperEngine::SetVideo(const std::wstring& path) {
    if (m_engine == nullptr) return false;
    if (!PathFileExistsW(path.c_str())) return false;

    // SetSource butuh URL, bukan path mentah
    constexpr DWORD kMaxUrlLen = 2084;
    wchar_t urlBuf[kMaxUrlLen];
    DWORD urlLen = kMaxUrlLen;
    HRESULT hr = UrlCreateFromPathW(path.c_str(), urlBuf, &urlLen, 0);
    if (FAILED(hr)) return false;

    BSTR bstrUrl = SysAllocString(urlBuf);
    if (bstrUrl == nullptr) return false;

    hr = m_engine->SetSource(bstrUrl);
    SysFreeString(bstrUrl);
    if (FAILED(hr)) return false;

    m_engine->SetLoop(TRUE);
    m_engine->SetMuted(TRUE);
    return true;
}

void WallpaperEngine::OnMetadataLoaded() {
    UpdateVideoRect();
    if (m_engine) m_engine->Play();

    if (m_engine && m_hwnd) {
        DWORD nativeW = 0, nativeH = 0;
        m_engine->GetNativeVideoSize(&nativeW, &nativeH);
        RECT rc;
        GetClientRect(m_hwnd, &rc);
        wchar_t buf[256];
        swprintf_s(buf, L"[Metadata] Video native: %ux%u | Window render: %ldx%ld",
                   nativeW, nativeH, rc.right - rc.left, rc.bottom - rc.top);
        AppendDebugLog(buf);
    }
}

void WallpaperEngine::OnResize() {
    UpdateVideoRect();
}

void WallpaperEngine::UpdateVideoRect() {
    if (m_hwnd == nullptr) return;
    GetClientRect(m_hwnd, &m_dstRect);
    if (m_swapChain != nullptr) {
        m_swapChain->ResizeBuffers(0, m_dstRect.right - m_dstRect.left,
                                    m_dstRect.bottom - m_dstRect.top,
                                    DXGI_FORMAT_UNKNOWN, 0);
    }
}

void WallpaperEngine::SetFpsLimit(int fps) {
    m_fpsLimit = fps;
}

void WallpaperEngine::TrimWorkingSet() {
    // Lepas physical RAM yang gak lagi dipakai balik ke OS (working set trim).
    // Commit/reserve tetap ada, tapi RSS di Task Manager turun signifikan.
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
}

void WallpaperEngine::Pause() {
    if (m_paused || m_engine == nullptr) return;
    m_engine->Pause();
    m_paused = true;
    TrimWorkingSet();
}

void WallpaperEngine::Resume() {
    if (!m_paused || m_engine == nullptr) return;
    m_paused = false;
    m_engine->Play();
}

void WallpaperEngine::RenderLoop() {
    IDXGIOutput* output = nullptr;
    m_swapChain->GetContainingOutput(&output);

    MFVideoNormalizedRect srcRect{0.0f, 0.0f, 1.0f, 1.0f};
    MFARGB borderColor{0, 0, 0, 0};
    ULONGLONG lastPresent = GetTickCount64();

    while (m_renderThreadRunning) {
        if (m_paused) {
            Sleep(200); // idle, gak decode/present, gak gambar apapun
            continue;
        }

        if (output != nullptr) {
            output->WaitForVBlank();
        } else {
            Sleep(16);
        }

        int fpsLimit = m_fpsLimit;
        if (fpsLimit > 0) {
            ULONGLONG now = GetTickCount64();
            ULONGLONG minInterval = 1000 / static_cast<ULONGLONG>(fpsLimit);
            if (now - lastPresent < minInterval) continue;
            lastPresent = now;
        }

        LONGLONG pts = 0;
        if (m_engine->OnVideoStreamTick(&pts) == S_OK) {
            ID3D11Texture2D* backBuffer = nullptr;
            if (SUCCEEDED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) {
                m_engineEx->TransferVideoFrame(backBuffer, &srcRect, &m_dstRect, &borderColor);
                backBuffer->Release();
                m_swapChain->Present(1, 0);
            }
        }
    }

    if (output != nullptr) output->Release();
}

void WallpaperEngine::Shutdown() {
    if (m_renderThreadRunning) {
        m_renderThreadRunning = false;
        if (m_renderThread.joinable()) m_renderThread.join();
    }
    if (m_swapChain != nullptr) {
        m_swapChain->Release();
        m_swapChain = nullptr;
    }
    if (m_engineEx != nullptr) {
        m_engineEx->Release();
        m_engineEx = nullptr;
    }
    if (m_engine != nullptr) {
        m_engine->Shutdown();
        m_engine->Release();
        m_engine = nullptr;
    }
    if (m_notify != nullptr) {
        m_notify->Release();
        m_notify = nullptr;
    }
    if (m_hwnd != nullptr) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    if (m_dxgiManager != nullptr) {
        m_dxgiManager->Release();
        m_dxgiManager = nullptr;
    }
    if (m_d3dContext != nullptr) {
        m_d3dContext->Release();
        m_d3dContext = nullptr;
    }
    if (m_d3dDevice != nullptr) {
        m_d3dDevice->Release();
        m_d3dDevice = nullptr;
    }
    if (m_mfStarted) {
        MFShutdown();
        m_mfStarted = false;
    }
}
