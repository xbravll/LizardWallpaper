cmake_minimum_required(VERSION 3.20)
project(LizardWallpaper CXX)

if(WIN32)
    enable_language(RC) # dibutuhkan biar app.rc (manifest) ikut ke-compile di MinGW/windres maupun MSVC
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT WIN32)
    message(FATAL_ERROR "LizardWallpaper hanya bisa dibuild untuk Windows (pakai Media Foundation).")
endif()

add_executable(LizardWallpaper WIN32
    src/main.cpp
    src/WallpaperEngine.cpp
    src/TrayApp.cpp
    src/Config.cpp
    src/Autostart.cpp
)

target_include_directories(LizardWallpaper PRIVATE src)

# Wajib UNICODE dulu. MSVC otomatis pakai wWinMain kalau UNICODE didefine,
# tapi MinGW butuh flag -municode eksplisit di compile+link, kalau tidak
# linker tetap nyari WinMain (ANSI) walau kita definisikan wWinMain.
target_compile_definitions(LizardWallpaper PRIVATE UNICODE _UNICODE)
if(MINGW)
    target_compile_options(LizardWallpaper PRIVATE -municode)
    target_link_options(LizardWallpaper PRIVATE
        -municode
        -static-libgcc
        -static-libstdc++
        -static  # bundle libwinpthread juga — exe jadi standalone, tidak butuh DLL MinGW di luar MSYS2
    )
endif()

# Hanya link library native Windows yang benar-benar dipakai — tidak ada dependency luar.
target_link_libraries(LizardWallpaper PRIVATE
    mfplat
    mfuuid
    d3d11
    dxgi
    ole32
    oleaut32
    shell32
    shlwapi
    comctl32
    comdlg32
    wtsapi32
)

# Manifest (via .rc) supaya common controls (Explorer file dialog, dsb) pakai tema modern, bukan style 95.
target_sources(LizardWallpaper PRIVATE resources/app.rc)
