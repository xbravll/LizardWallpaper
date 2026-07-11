#include "Autostart.h"
#include <windows.h>
#include <string>

namespace {

const wchar_t* kRunKeyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* kValueName = L"LizardWallpaper";

std::wstring GetExePath() {
    wchar_t buf[MAX_PATH];
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len == 0 || len == MAX_PATH) return L"";
    return std::wstring(buf, len);
}

} // namespace

namespace Autostart {

bool Enable() {
    std::wstring exePath = GetExePath();
    if (exePath.empty()) return false;

    std::wstring command = L"\"" + exePath + L"\" --silent";

    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }

    LONG result = RegSetValueExW(
        key, kValueName, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(command.c_str()),
        static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));

    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

bool Disable() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }

    LONG result = RegDeleteValueW(key, kValueName);
    RegCloseKey(key);

    // Value yang memang sudah tidak ada bukan kegagalan buat caller.
    return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
}

bool IsEnabled() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }

    LONG result = RegQueryValueExW(key, kValueName, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

}
