#include "TrayApp.h"
#include "Config.h"
#include "Autostart.h"
#include "resource.h"
#include <commdlg.h>
#include <shellapi.h>
#include <wtsapi32.h>

namespace {
const wchar_t* kTrayWindowClass = L"LizardWallpaperTrayWindow";
constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT_PTR kOcclusionTimerId = 1;
constexpr UINT kOcclusionCheckMs = 5000; // cek tiap 5 detik, gak perlu lebih sering

enum MenuId : UINT {
    ID_CREDIT = 1000,
    ID_CHOOSE_VIDEO = 1001,
    ID_TOGGLE_AUTOSTART = 1002,
    ID_EXIT = 1003,
    ID_FPS_UNLIMITED = 1010,
    ID_FPS_60 = 1011,
    ID_FPS_30 = 1012,
    ID_FPS_24 = 1013,
    ID_FPS_15 = 1014,
};
}

LRESULT CALLBACK TrayApp::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    TrayApp* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<TrayApp*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<TrayApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT TrayApp::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_TRAYICON:
            if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP) {
                ShowContextMenu(hwnd);
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case ID_CHOOSE_VIDEO: OnChooseVideo(hwnd); return 0;
                case ID_TOGGLE_AUTOSTART: OnToggleAutostart(); return 0;
                case ID_FPS_UNLIMITED: OnSetFpsLimit(0); return 0;
                case ID_FPS_60: OnSetFpsLimit(60); return 0;
                case ID_FPS_30: OnSetFpsLimit(30); return 0;
                case ID_FPS_24: OnSetFpsLimit(24); return 0;
                case ID_FPS_15: OnSetFpsLimit(15); return 0;
                case ID_EXIT: OnExit(hwnd); return 0;
            }
            return 0;

        case WM_WTSSESSION_CHANGE:
            if (wParam == WTS_SESSION_LOCK) {
                m_engine.Pause();
            } else if (wParam == WTS_SESSION_UNLOCK) {
                m_engine.Resume();
            }
            return 0;

        case WM_TIMER:
            if (wParam == kOcclusionTimerId) CheckOcclusion();
            return 0;

        case WM_DESTROY:
            WTSUnRegisterSessionNotification(hwnd);
            KillTimer(hwnd, kOcclusionTimerId);
            Shell_NotifyIconW(NIM_DELETE, &m_nid);
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

bool TrayApp::Initialize(HINSTANCE hInstance, bool silentStart) {
    m_silentStart = silentStart;

    HICON appIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APPICON));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kTrayWindowClass;
    wc.hIcon = appIcon;
    wc.hIconSm = appIcon;
    RegisterClassExW(&wc);

    // Message-only window, tidak pernah ditampilkan
    m_hwnd = CreateWindowExW(0, kTrayWindowClass, L"LizardWallpaper",
                              WS_OVERLAPPEDWINDOW, 0, 0, 0, 0,
                              nullptr, nullptr, hInstance, this);
    if (m_hwnd == nullptr) return false;

    WTSRegisterSessionNotification(m_hwnd, NOTIFY_FOR_THIS_SESSION);
    SetTimer(m_hwnd, kOcclusionTimerId, kOcclusionCheckMs, nullptr);

    m_nid.cbSize = sizeof(m_nid);
    m_nid.hWnd = m_hwnd;
    m_nid.uID = 1;
    m_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    m_nid.uCallbackMessage = WM_TRAYICON;
    m_nid.hIcon = appIcon;
    wcscpy_s(m_nid.szTip, L"LizardWallpaper");
    Shell_NotifyIconW(NIM_ADD, &m_nid);

    if (!m_engine.Initialize()) {
        MessageBoxW(nullptr,
            L"Gagal inisialisasi Media Foundation / render window.\n"
            L"Pastikan Windows Media Feature Pack terpasang.",
            L"LizardWallpaper", MB_ICONERROR);
        return false;
    }

    // Auto-restore video terakhir
    Config::Data cfg = Config::Load();
    m_fpsLimit = cfg.fpsLimit;
    m_engine.SetFpsLimit(m_fpsLimit);
    Config::Save(cfg); // pastikan config.ini langsung ada dengan default, walau user belum ubah apa-apa
    if (!cfg.videoPath.empty()) {
        if (!m_engine.SetVideo(cfg.videoPath)) {
            if (!m_silentStart) {
                MessageBoxW(nullptr,
                    L"Video terakhir tidak ditemukan/tidak valid lagi.\n"
                    L"Pilih video baru lewat menu tray icon.",
                    L"LizardWallpaper", MB_ICONWARNING);
            }
        }
    } else if (!m_silentStart) {
        ShowFirstRunBalloon();
    }

    return true;
}

void TrayApp::ShowFirstRunBalloon() {
    m_nid.uFlags |= NIF_INFO;
    wcscpy_s(m_nid.szInfoTitle, L"LizardWallpaper aktif");
    wcscpy_s(m_nid.szInfo, L"Klik kanan icon ini untuk pilih video wallpaper.");
    m_nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &m_nid);
    m_nid.uFlags &= ~NIF_INFO;
}

void TrayApp::ShowContextMenu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING | MF_DISABLED | MF_GRAYED, ID_CREDIT, L"LNR | FEBRYAN");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_CHOOSE_VIDEO, L"Pilih Video...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU fpsMenu = CreatePopupMenu();
    AppendMenuW(fpsMenu, MF_STRING | (m_fpsLimit == 0 ? MF_CHECKED : MF_UNCHECKED), ID_FPS_UNLIMITED, L"Unlimited (VSync)");
    AppendMenuW(fpsMenu, MF_STRING | (m_fpsLimit == 60 ? MF_CHECKED : MF_UNCHECKED), ID_FPS_60, L"60 FPS");
    AppendMenuW(fpsMenu, MF_STRING | (m_fpsLimit == 30 ? MF_CHECKED : MF_UNCHECKED), ID_FPS_30, L"30 FPS");
    AppendMenuW(fpsMenu, MF_STRING | (m_fpsLimit == 24 ? MF_CHECKED : MF_UNCHECKED), ID_FPS_24, L"24 FPS");
    AppendMenuW(fpsMenu, MF_STRING | (m_fpsLimit == 15 ? MF_CHECKED : MF_UNCHECKED), ID_FPS_15, L"15 FPS");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(fpsMenu), L"Batas FPS");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (Autostart::IsEnabled() ? MF_CHECKED : MF_UNCHECKED),
                ID_TOGGLE_AUTOSTART, L"Autostart saat Windows nyala");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_EXIT, L"Keluar");

    // Wajib foreground dulu, atau menu tidak hilang saat klik di luar
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);

    DestroyMenu(menu);
}

void TrayApp::OnChooseVideo(HWND hwnd) {
    wchar_t fileBuf[MAX_PATH] = L"";

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"Video (*.mp4;*.mkv;*.webm;*.avi)\0*.mp4;*.mkv;*.webm;*.avi\0Semua file\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = L"Pilih video untuk wallpaper";

    if (!GetOpenFileNameW(&ofn)) return; // user cancel — bukan error

    std::wstring path = fileBuf;
    if (!m_engine.SetVideo(path)) {
        MessageBoxW(hwnd,
            L"Video tidak bisa dibuka. Kemungkinan codec tidak didukung "
            L"Media Foundation di Windows ini — coba convert ke mp4 (h264).",
            L"LizardWallpaper", MB_ICONERROR);
        return;
    }

    Config::Data cfg = Config::Load();
    cfg.videoPath = path;
    Config::Save(cfg);
}

void TrayApp::OnToggleAutostart() {
    bool currentlyOn = Autostart::IsEnabled();
    bool success = currentlyOn ? Autostart::Disable() : Autostart::Enable();

    if (!success) {
        MessageBoxW(nullptr, L"Gagal mengubah pengaturan autostart di registry.",
                     L"LizardWallpaper", MB_ICONERROR);
        return;
    }

    Config::Data cfg = Config::Load();
    cfg.autostart = !currentlyOn;
    Config::Save(cfg);
}

void TrayApp::OnSetFpsLimit(int fps) {
    m_fpsLimit = fps;
    m_engine.SetFpsLimit(fps);

    Config::Data cfg = Config::Load();
    cfg.fpsLimit = fps;
    Config::Save(cfg);
}

void TrayApp::OnExit(HWND hwnd) {
    DestroyWindow(hwnd);
}

void TrayApp::CheckOcclusion() {
    HWND fg = GetForegroundWindow();
    if (fg == nullptr || IsIconic(fg)) {
        m_engine.Resume();
        return;
    }

    wchar_t className[64];
    GetClassNameW(fg, className, 64);
    if (wcscmp(className, L"Progman") == 0 || wcscmp(className, L"WorkerW") == 0 ||
        wcscmp(className, L"Shell_TrayWnd") == 0) {
        m_engine.Resume();
        return;
    }

    RECT winRect;
    HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof(mi) };
    if (!GetWindowRect(fg, &winRect) || !GetMonitorInfoW(mon, &mi)) {
        m_engine.Resume();
        return;
    }

    // Window aktif nutupin minimal seluruh area kerja monitor (maximized/fullscreen)
    bool coversScreen = winRect.left <= mi.rcWork.left && winRect.top <= mi.rcWork.top &&
                         winRect.right >= mi.rcWork.right && winRect.bottom >= mi.rcWork.bottom;

    if (coversScreen) {
        m_engine.Pause();
    } else {
        m_engine.Resume();
    }
}

void TrayApp::Run() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}
