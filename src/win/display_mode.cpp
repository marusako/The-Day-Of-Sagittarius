#include "display_mode.h"

#include <algorithm>

#include "core/view.h"

namespace tdos {
namespace win {

void placeWindowed(HWND hwnd) {
    SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(kWindowedStyle | WS_VISIBLE));
    RECT rc = {0, 0, kGameScreenWidth, kGameScreenHeight};
    AdjustWindowRectEx(&rc, kWindowedStyle, GetMenu(hwnd) != nullptr, 0);
    const int w = static_cast<int>(rc.right - rc.left);
    const int h = static_cast<int>(rc.bottom - rc.top);
    const int x = std::max(0, (GetSystemMetrics(SM_CXSCREEN) - w) / 2);
    const int y = std::max(0, (GetSystemMetrics(SM_CYSCREEN) - h) / 2);
    SetWindowPos(hwnd, HWND_NOTOPMOST, x, y, w, h, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

bool enterFullscreen(HWND hwnd) {
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    dm.dmPelsWidth = static_cast<DWORD>(kGameScreenWidth);
    dm.dmPelsHeight = static_cast<DWORD>(kGameScreenHeight);
    dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    // デバイス名に nullptr を渡すと、メインのディスプレイが対象になる。
    if (ChangeDisplaySettingsExW(nullptr, &dm, nullptr, CDS_FULLSCREEN, nullptr) != DISP_CHANGE_SUCCESSFUL) return false;
    SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(WS_POPUP | WS_CLIPCHILDREN | WS_VISIBLE));
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, kGameScreenWidth, kGameScreenHeight, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    return true;
}

void leaveFullscreen(HWND hwnd) {
    ChangeDisplaySettingsExW(nullptr, nullptr, nullptr, 0, nullptr);
    if (hwnd && IsWindow(hwnd)) placeWindowed(hwnd);
}

}  // namespace win
}  // namespace tdos
