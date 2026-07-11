# LizardWallpaper

Live wallpaper video-loop yang ringan buat Windows. Tanpa iklan, tanpa
dependency eksternal (nggak pakai Electron/libVLC/libmpv) — cuma Win32 API +
Windows Media Foundation yang sudah built-in di Windows.

## Cara pakai

1. Jalankan `LizardWallpaper.exe`
2. Klik kanan icon di system tray → **Pilih Video...**
3. Pilih file mp4/mkv/avi (lihat catatan codec di bawah)
4. Klik kanan lagi → centang **Autostart saat Windows nyala** kalau mau video
   yang sama otomatis ke-apply lagi tiap restart PC

Video path terakhir + status autostart disimpan di
`%APPDATA%\LizardWallpaper\config.ini`.

## Build

Ada 2 opsi, pilih yang paling ringan buat lo:

### Opsi A — MSYS2 + MinGW-w64 (command-line, ~500MB, tanpa IDE)

1. Install [MSYS2](https://www.msys2.org/)
2. Buka terminal **"MSYS2 MinGW64"** (bukan "MSYS2 MSYS")
3. Install toolchain sekali saja:
   ```
   pacman -S mingw-w64-x86_64-toolchain mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja
   ```
4. Build:
   ```
   cd /c/path/ke/LizardWallpaper
   cmake -G Ninja -B build
   cmake --build build
   ```
   Exe ada di `build/LizardWallpaper.exe`

### Opsi B — Visual Studio Build Tools (bukan full Visual Studio)

Download dari [visualstudio.microsoft.com/downloads](https://visualstudio.microsoft.com/downloads/) →
"Tools for Visual Studio" → **Build Tools for Visual Studio** (cuma compiler,
~2-3GB, tanpa editor/IDE). Lalu dari "x64 Native Tools Command Prompt":

```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Hasil exe ada di `build\Release\LizardWallpaper.exe`.

Tidak ada langkah `vcpkg install` atau semacamnya di kedua opsi — semua library yang dilink
(`mfplat`, `mfuuid`, `ole32`, `shell32`, `shlwapi`, `comdlg32`, `comctl32`)
sudah ada di setiap instalasi Windows.

## Codec / format video

- **mp4 (h264)** — selalu jalan, direkomendasikan.
- **mkv, avi** — jalan kalau codec-nya didukung Media Foundation di Windows
  yang bersangkutan (biasanya h264 di dalam mkv juga aman).
- **webm (vp9)** — tergantung apakah "Web Media Extensions" terpasang di
  Windows tersebut (biasanya sudah default di Windows 10 1903+/Win11, tapi
  tidak 100% terjamin di semua instalasi).
- **GIF** — **tidak didukung** oleh IMFMediaEngine sebagai media source.
  Convert dulu ke mp4 kalau sumbernya GIF (mis. pakai ffmpeg:
  `ffmpeg -i in.gif -movflags faststart -pix_fmt yuv420p out.mp4`).

## Kenapa pendekatan ini ("WorkerW + Media Foundation")

- **WorkerW**: teknik standar buat naruh window custom di belakang icon
  desktop, dipakai juga sama Wallpaper Engine dan sejenisnya. Windows tidak
  expose API resmi buat ini, tapi caranya (kirim pesan `0x052C` ke Progman lalu
  cari window `WorkerW`) sudah stabil dan dipakai luas selama bertahun-tahun.
- **Media Foundation** dipilih daripada libmpv/libVLC karena sudah
  built-in — nggak nambah size ke exe/installer, dan nggak ada proses decode
  eksternal yang perlu di-manage. Trade-off-nya cakupan codec sedikit lebih
  sempit dibanding ffmpeg-based player.

## Simplifikasi yang sengaja diambil (biar tetap ringan & simpel)

- **Single monitor** — render cuma di layar primary (`SM_CXSCREEN`/`SM_CYSCREEN`).
  Kalau butuh multi-monitor, WorkerW-nya perlu diperluas ke virtual screen
  (`SM_CXVIRTUALSCREEN`) dan video di-tile/stretch per monitor — bisa
  ditambahkan belakangan kalau memang perlu.
- **Stretch fill**, bukan aspect-fit — video selalu diisi penuh ke layar tanpa
  letterbox. Kalau video rasio-nya beda jauh dari layar, gambar akan sedikit
  ter-crop/stretch.
- **Tidak ada window pengaturan terpisah** — semua kontrol lewat menu tray
  klik-kanan, karena cuma ada 2 opsi (pilih video, toggle autostart). GUI
  penuh baru worth ditambahkan kalau fiturnya nambah (mis. volume, playlist,
  jadwal ganti wallpaper per waktu).
