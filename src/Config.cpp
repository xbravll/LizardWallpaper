#include "Config.h"
#include <windows.h>
#include <shlobj.h>
#include <fstream>
#include <sstream>

namespace {

std::wstring GetConfigPath() {
    std::wstring dir = Config::GetAppDataDir();
    if (dir.empty()) return L"";
    return dir + L"\\config.ini";
}

} // namespace

namespace Config {

std::wstring GetAppDataDir() {
    PWSTR appDataPath = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appDataPath))) {
        dir = appDataPath;
        dir += L"\\LizardWallpaper";
        CoTaskMemFree(appDataPath);
    }
    return dir;
}

Data Load() {
    Data data;
    std::wstring path = GetConfigPath();
    if (path.empty()) return data;

    std::wifstream file(path.c_str());
    if (!file.is_open()) return data; // belum ada config = normal, first run

    std::wstring line;
    while (std::getline(file, line)) {
        // Buang trailing \r kalau file ditulis di Windows sebelumnya lalu dibaca ulang.
        if (!line.empty() && line.back() == L'\r') line.pop_back();

        auto sep = line.find(L'=');
        if (sep == std::wstring::npos) continue;

        std::wstring key = line.substr(0, sep);
        std::wstring value = line.substr(sep + 1);

        if (key == L"VideoPath") {
            data.videoPath = value;
        } else if (key == L"Autostart") {
            data.autostart = (value == L"1");
        } else if (key == L"FpsLimit") {
            data.fpsLimit = _wtoi(value.c_str());
        }
    }
    return data;
}

bool Save(const Data& data) {
    std::wstring dir = GetAppDataDir();
    if (dir.empty()) return false;

    // Buat folder kalau belum ada. ERROR_ALREADY_EXISTS bukan kegagalan.
    if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        return false;
    }

    std::wstring path = GetConfigPath();
    std::wofstream file(path.c_str(), std::ios::trunc);
    if (!file.is_open()) return false;

    file << L"VideoPath=" << data.videoPath << L"\n";
    file << L"Autostart=" << (data.autostart ? L"1" : L"0") << L"\n";
    file << L"FpsLimit=" << data.fpsLimit << L"\n";

    return file.good();
}

}
