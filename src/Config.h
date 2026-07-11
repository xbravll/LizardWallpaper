#pragma once
#include <string>

// Config plain text di %APPDATA%\LizardWallpaper\config.ini
namespace Config {

struct Data {
    std::wstring videoPath;
    bool autostart = false;
    int fpsLimit = 0;
};

std::wstring GetAppDataDir();
Data Load();
bool Save(const Data& data);

}
