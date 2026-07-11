#pragma once

// Autostart lewat HKCU\...\Run — tidak butuh admin, dan cukup andal karena
// dijalankan Windows setelah user login (saat itu explorer.exe/WorkerW sudah siap).
namespace Autostart {

// Menambahkan/menghapus entry autostart untuk exe app ini sendiri.
// silentFlag=true berarti dijalankan dengan argumen --silent (skip notifikasi first-run).
bool Enable();
bool Disable();
bool IsEnabled();

}
