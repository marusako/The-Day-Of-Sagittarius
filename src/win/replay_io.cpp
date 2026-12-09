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

#include <algorithm>
#include <functional>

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

std::vector<std::wstring> listReplayFiles() {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((exeFolder() + L"replays\\*.tdosr").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return names;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) names.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(names.begin(), names.end(), std::greater<std::wstring>());
    if (names.size() > 100) names.resize(100);
    return names;
}

bool readReplayFile(const std::wstring& name, std::string& text) {
    HANDLE h = CreateFileW((exeFolder() + L"replays\\" + name).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size) || size.QuadPart > 64 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    text.assign(static_cast<size_t>(size.QuadPart), '\0');
    DWORD got = 0;
    const BOOL ok = text.empty() ? TRUE : ReadFile(h, &text[0], static_cast<DWORD>(text.size()), &got, nullptr);
    CloseHandle(h);
    return ok && got == text.size();
}

}  // namespace win
}  // namespace tdos
