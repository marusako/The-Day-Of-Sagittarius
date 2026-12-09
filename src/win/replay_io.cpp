#include "replay_io.h"

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace tdos {
namespace win {

namespace {

std::wstring exeFolder() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return std::wstring();
    std::wstring path(buf, n);
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
}

}  // namespace

bool writeReplayFile(const std::string& baseName, const std::string& text, std::wstring& name, std::wstring& error) {
    const std::wstring dir = exeFolder() + L"replays";
    if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        error = L"replays フォルダーを作れませんでした";
        return false;
    }
    const std::wstring tmp = dir + L"\\.replay.tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        error = L"ファイルを書き込めませんでした";
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(h);
    if (!ok || written != text.size()) {
        DeleteFileW(tmp.c_str());
        error = L"ファイルを書き込めませんでした";
        return false;
    }
    const std::wstring base(baseName.begin(), baseName.end());  // ASCII だけ
    for (int n = 1; n <= 99; ++n) {
        const std::wstring file = base + (n == 1 ? L"" : L"_" + std::to_wstring(n)) + L".tdosr";
        if (MoveFileExW(tmp.c_str(), (dir + L"\\" + file).c_str(), 0)) {  // 同名があれば失敗するので、次の番号へ
            name = file;
            return true;
        }
        if (GetLastError() != ERROR_ALREADY_EXISTS && GetLastError() != ERROR_FILE_EXISTS) break;
    }
    DeleteFileW(tmp.c_str());
    error = L"保存できませんでした";
    return false;
}

}  // namespace win
}  // namespace tdos
