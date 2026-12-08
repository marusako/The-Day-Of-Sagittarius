#include "updater.h"

#include <winhttp.h>
// bcrypt.h は windows.h の後に読む。
#include <bcrypt.h>

#include <algorithm>
#include <cstdlib>
#include <cwchar>
#include <functional>
#include <string>
#include <vector>

#include "core/update.h"
#include "core/version.h"

#ifndef TDOS_BUILD_ID
#define TDOS_BUILD_ID "dev"
#endif

namespace tdos {
namespace win {

namespace {

constexpr const char* kBuildId = TDOS_BUILD_ID;

// URL と zip の名前は ASCII なので、1 文字ずつ広げる。
std::wstring ascii(const char* s) { return std::wstring(s, s + std::char_traits<char>::length(s)); }
// zip の中の実行ファイルの名前は日本語（TDOS-α.exe・TDOS-β.exe）を含むので、UTF-8 から変換する。
std::wstring fromUtf8(const char* s) {
    const int len = static_cast<int>(std::char_traits<char>::length(s));
    if (len == 0) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s, len, nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, len, &w[0], n);
    return w;
}

const std::wstring kBaseUrl = ascii(kUpdateBaseUrl);
const wchar_t kMsgTitle[] = L"アップデート";
const std::wstring kZipName = ascii(kUpdateZipName);   // 配布物の名前
const std::wstring kExeInZip = fromUtf8(kUpdateExeName);  // 配布物の中の実行ファイル
const wchar_t kDownloadName[] = L"tdos_update.zip";         // 取得した配布物の一時保存先（利用者の zip と重ならない名前）
// 旧版（tdos.exe・win.zip）が残しうる一時ファイル。
const wchar_t* const kLegacyLeftovers[] = {L"win.zip", L"tdos.new.exe"};
const wchar_t kLegacyOldExe[] = L"tdos.old.exe";
// 更新で起動した新しい版に付ける引数（直後に古いプロセスの id が続く）。
const wchar_t kAfterUpdateArg[] = L"--after-update";
const wchar_t kTmpDirName[] = L"tdos_update_tmp";

constexpr size_t kMaxTextBytes = 4096;
constexpr size_t kMaxZipBytes = 64u * 1024u * 1024u;
constexpr int kTimeoutMs = 15000;

bool g_busy = false;  // 更新処理中（二重起動の防止。UI スレッドだけが触る）

// ---------- パス ----------

std::wstring selfPath() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return std::wstring();
    return std::wstring(buf, n);
}

std::wstring folderOf(const std::wstring& path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? std::wstring() : path.substr(0, p + 1);  // 末尾の区切りを含む
}

// 実行ファイルのパスから拡張子を除いたもの。入れ替え用の一時ファイル名の元にする。
std::wstring stemOf(const std::wstring& path) {
    const size_t dot = path.find_last_of(L'.');
    return dot == std::wstring::npos || dot < folderOf(path).size() ? path : path.substr(0, dot);
}

// ---------- HTTP ----------

// url の内容を out に取る。成功（ステータス 200 かつ上限以内）で true。リダイレクトは追従する。
bool httpGet(const std::wstring& url, size_t maxBytes, std::string& out) {
    out.clear();
    URL_COMPONENTSW uc = {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {};
    wchar_t path[2048] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = static_cast<DWORD>(sizeof(host) / sizeof(host[0]));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = static_cast<DWORD>(sizeof(path) / sizeof(path[0]));
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) return false;

    bool ok = false;
    HINTERNET session = WinHttpOpen(L"TDOS-Updater", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET conn = nullptr;
    HINTERNET req = nullptr;
    if (session) {
        WinHttpSetTimeouts(session, kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);
        conn = WinHttpConnect(session, host, uc.nPort, 0);
    }
    if (conn) {
        const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        req = WinHttpOpenRequest(conn, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    }
    if (req && WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0;
        DWORD size = sizeof(status);
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) &&
            status == 200) {
            ok = true;
            std::vector<char> buf(16 * 1024);
            for (;;) {
                DWORD got = 0;
                if (!WinHttpReadData(req, buf.data(), static_cast<DWORD>(buf.size()), &got)) {
                    ok = false;
                    break;
                }
                if (got == 0) break;
                if (out.size() + got > maxBytes) {
                    ok = false;
                    break;
                }
                out.append(buf.data(), got);
            }
        }
    }
    if (req) WinHttpCloseHandle(req);
    if (conn) WinHttpCloseHandle(conn);
    if (session) WinHttpCloseHandle(session);
    if (!ok) out.clear();
    return ok;
}

bool writeFile(const std::wstring& path, const std::string& data) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    size_t pos = 0;
    while (pos < data.size()) {
        DWORD want = static_cast<DWORD>(std::min<size_t>(data.size() - pos, 1u << 20));
        DWORD wrote = 0;
        if (!WriteFile(h, data.data() + pos, want, &wrote, nullptr) || wrote == 0) {
            ok = false;
            break;
        }
        pos += wrote;
    }
    if (!CloseHandle(h)) ok = false;
    return ok;
}

// ---------- SHA256 ----------

std::string sha256Hex(const std::string& data) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return std::string();
    unsigned char digest[32] = {};
    const NTSTATUS st = BCryptHash(alg, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
                                   static_cast<ULONG>(data.size()), digest, sizeof(digest));
    BCryptCloseAlgorithmProvider(alg, 0);
    if (st < 0) return std::string();
    static const char kHex[] = "0123456789abcdef";
    std::string hex;
    for (unsigned char b : digest) {
        hex += kHex[b >> 4];
        hex += kHex[b & 15];
    }
    return hex;
}

// ---------- 更新確認 ----------

enum class Check { Latest, Available, Failed };

Check checkRemote() {
    std::string text;
    if (!httpGet(kBaseUrl + L"build-id.txt", kMaxTextBytes, text)) return Check::Failed;
    // 取得はできたが 40 桁の 16 進でない（別のページ等）ものは失敗扱い。"x" は常に「異なる」ローカル値。
    if (!shouldUpdate("x", text)) return Check::Failed;
    return shouldUpdate(kBuildId, text) ? Check::Available : Check::Latest;
}

// ---------- スレッド実行と待機表示 ----------

struct Job {
    std::function<void()> fn;
};

DWORD WINAPI jobProc(LPVOID p) {
    Job* job = static_cast<Job*>(p);
    job->fn();
    delete job;
    return 0;
}

// fn を別スレッドで実行しながら、owner を無効にして小さな表示窓と待機カーソルを出し、完了まで待つ。
void runWithProgress(HWND owner, const wchar_t* text, std::function<void()> fn) {
    HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!done) {
        fn();
        return;
    }
    Job* job = new Job{[fn, done]() {
        fn();
        SetEvent(done);
    }};

    RECT r = {};
    if (!owner || !GetWindowRect(owner, &r)) {
        r.left = 0;
        r.top = 0;
        r.right = GetSystemMetrics(SM_CXSCREEN);
        r.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    const int w = 320;
    const int h = 64;
    HWND popup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"STATIC", text,
                                 WS_POPUP | WS_VISIBLE | WS_BORDER | SS_CENTER | SS_CENTERIMAGE,
                                 (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h, owner, nullptr,
                                 GetModuleHandleW(nullptr), nullptr);
    if (popup) SendMessageW(popup, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    if (owner) EnableWindow(owner, FALSE);

    HANDLE th = CreateThread(nullptr, 0, jobProc, job, 0, nullptr);
    if (th) {
        CloseHandle(th);
        HCURSOR wait = LoadCursorW(nullptr, IDC_WAIT);
        while (WaitForSingleObject(done, 0) != WAIT_OBJECT_0) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    PostQuitMessage(static_cast<int>(msg.wParam));
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            SetCursor(wait);
            MsgWaitForMultipleObjects(1, &done, FALSE, 50, QS_ALLINPUT);
        }
    } else {
        job->fn();  // スレッドを作れなかったときは UI スレッドで実行する
        delete job;
    }

    if (owner) EnableWindow(owner, TRUE);
    if (popup) DestroyWindow(popup);
    if (owner) SetForegroundWindow(owner);
    CloseHandle(done);
}

// ---------- 展開と入れ替え ----------

bool deleteTree(const std::wstring& dir) {
    // フォルダの中身ごと消す（シンボリックリンク先には入らない）。
    std::wstring pattern = dir + L"\\*";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = fd.cFileName;
            if (name == L"." || name == L"..") continue;
            const std::wstring full = dir + L"\\" + name;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) deleteTree(full);
            } else {
                SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(full.c_str());
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return RemoveDirectoryW(dir.c_str()) != 0;
}

// 展開したフォルダの中の実行ファイルのパス。決まった名前のファイルがあればそれ、なければ（展開で名前の文字が崩れた場合の備え）
// 最初に見つかった .exe。なければ空。
std::wstring findExtractedExe(const std::wstring& dir) {
    const std::wstring expected = dir + L"\\" + kExeInZip;
    if (GetFileAttributesW(expected.c_str()) != INVALID_FILE_ATTRIBUTES) return expected;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.exe").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return std::wstring();
    const std::wstring found = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? std::wstring() : dir + L"\\" + fd.cFileName;
    FindClose(h);
    return found;
}

// tar.exe -xf zip -C dest（ウィンドウなし）。成功で true。
bool extractZip(const std::wstring& zip, const std::wstring& dest) {
    wchar_t sys[MAX_PATH] = {};
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return false;
    const std::wstring tar = std::wstring(sys) + L"\\tar.exe";
    std::wstring cmd = L"\"" + tar + L"\" -xf \"" + zip + L"\" -C \"" + dest + L"\"";
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(tar.c_str(), buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    bool ok = false;
    if (WaitForSingleObject(pi.hProcess, 120000) == WAIT_OBJECT_0) {
        DWORD code = 1;
        ok = GetExitCodeProcess(pi.hProcess, &code) && code == 0;
    } else {
        TerminateProcess(pi.hProcess, 1);
    }
    CloseHandle(pi.hProcess);
    return ok;
}

struct DownloadResult {
    bool ok = false;
    std::wstring error;  // ok が false のときの日本語メッセージ
};

// 配布の zip を取得して検証し、展開して newExe を作る。
DownloadResult downloadAndPrepare(const std::wstring& folder, const std::wstring& newExe) {
    DownloadResult res;
    const std::wstring zipPath = folder + kDownloadName;
    const std::wstring tmpDir = folder + kTmpDirName;

    std::string shaText;
    std::string zip;
    if (!httpGet(kBaseUrl + kZipName + L".sha256", kMaxTextBytes, shaText) ||
        !httpGet(kBaseUrl + kZipName, kMaxZipBytes, zip)) {
        res.error = L"更新ファイルを取得できませんでした。ネットワークを確認してください。";
        return res;
    }
    const std::string expected = parseSha256File(shaText);
    if (expected.empty() || sha256Hex(zip) != expected) {
        res.error = L"更新ファイルの検証に失敗しました。更新を中止します。";
        return res;
    }
    if (!writeFile(zipPath, zip)) {
        DeleteFileW(zipPath.c_str());
        res.error = L"このフォルダへ書き込めないため、更新できません。";
        return res;
    }
    deleteTree(tmpDir);
    if (!CreateDirectoryW(tmpDir.c_str(), nullptr) || !extractZip(zipPath, tmpDir)) {
        deleteTree(tmpDir);
        DeleteFileW(zipPath.c_str());
        res.error = L"更新ファイルを展開できませんでした。更新を中止します。";
        return res;
    }
    DeleteFileW(newExe.c_str());
    const std::wstring extracted = findExtractedExe(tmpDir);
    const bool moved = !extracted.empty() && MoveFileExW(extracted.c_str(), newExe.c_str(), 0) != 0;
    deleteTree(tmpDir);
    DeleteFileW(zipPath.c_str());
    if (!moved) {
        res.error = L"更新ファイルに実行ファイルが見つかりませんでした。更新を中止します。";
        return res;
    }
    res.ok = true;
    return res;
}

// 入れ替えて新しい版を起動する。成功で true。失敗したら元の名前に戻す。
bool swapAndLaunch(const std::wstring& self, const std::wstring& oldExe, const std::wstring& newExe) {
    DeleteFileW(oldExe.c_str());
    if (!MoveFileExW(self.c_str(), oldExe.c_str(), 0)) return false;
    if (!MoveFileExW(newExe.c_str(), self.c_str(), 0)) {
        MoveFileExW(oldExe.c_str(), self.c_str(), 0);
        return false;
    }
    // 新しい版には、この（古い）プロセスの id を渡す。古い窓が消える前に新しい窓を作ると、タスクバーのボタンが消えることがあるため、
    // 新しい版は古いプロセスの終了を待ってから窓を作る（waitForPreviousInstance）。
    std::wstring cmd = L"\"" + self + L"\" " + kAfterUpdateArg + L" " + std::to_wstring(GetCurrentProcessId());
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    const std::wstring dir = folderOf(self);
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(self.c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
        // 起動できなければ元に戻す。
        DeleteFileW(newExe.c_str());
        if (MoveFileExW(self.c_str(), newExe.c_str(), 0)) MoveFileExW(oldExe.c_str(), self.c_str(), 0);
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool performUpdate(HWND owner, HWND mainWnd) {
    const std::wstring self = selfPath();
    if (self.empty()) {
        MessageBoxW(owner, L"実行ファイルの場所を取得できませんでした。", kMsgTitle, MB_OK | MB_ICONERROR);
        return false;
    }
    const std::wstring folder = folderOf(self);
    const std::wstring oldExe = stemOf(self) + L".old.exe";  // 置き換え先は今の自分の名前のまま
    const std::wstring newExe = stemOf(self) + L".new.exe";

    DownloadResult res;
    runWithProgress(owner, L"更新ファイルを取得しています…", [&]() { res = downloadAndPrepare(folder, newExe); });
    if (!res.ok) {
        MessageBoxW(owner, res.error.c_str(), kMsgTitle, MB_OK | MB_ICONERROR);
        return false;
    }
    if (!swapAndLaunch(self, oldExe, newExe)) {
        DeleteFileW(newExe.c_str());
        MessageBoxW(owner, L"実行ファイルを入れ替えられませんでした。更新を中止します（今の版のまま使えます）。", kMsgTitle,
                    MB_OK | MB_ICONERROR);
        return false;
    }
    PostMessageW(mainWnd, kMsgUpdateQuit, 0, 0);
    return true;
}

struct BgArg {
    HWND notify;
};

DWORD WINAPI backgroundProc(LPVOID p) {
    BgArg* a = static_cast<BgArg*>(p);
    HWND notify = a->notify;
    delete a;
    if (checkRemote() == Check::Available) PostMessageW(notify, kMsgUpdateAvailable, 0, 0);
    return 0;
}

// ファイルを消す。消せたか、もともと無ければ true。
bool removeFile(const std::wstring& path) {
    return DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
}

// 旧プロセスの終了を待ちながら、残りを消す（旧 exe は直後まで実行中で消せないことがある）。
DWORD WINAPI cleanupProc(LPVOID p) {
    std::wstring* self = static_cast<std::wstring*>(p);
    const std::wstring folder = folderOf(*self);
    for (int i = 0; i < 20; ++i) {
        removeFile(folder + kDownloadName);
        deleteTree(folder + kTmpDirName);
        removeFile(stemOf(*self) + L".new.exe");
        for (const wchar_t* name : kLegacyLeftovers) removeFile(folder + name);
        const bool ownGone = removeFile(stemOf(*self) + L".old.exe");
        const bool legacyGone = removeFile(folder + kLegacyOldExe);
        if (ownGone && legacyGone) break;
        Sleep(500);
    }
    delete self;
    return 0;
}

}  // namespace

void waitForPreviousInstance() {
    const std::wstring cmd = GetCommandLineW();
    const size_t at = cmd.find(kAfterUpdateArg);
    if (at == std::wstring::npos) return;
    const DWORD pid = static_cast<DWORD>(std::wcstoul(cmd.c_str() + at + std::wcslen(kAfterUpdateArg), nullptr, 10));
    if (pid == 0) return;
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!h) return;  // すでに終わっている
    WaitForSingleObject(h, 15000);  // 古いプロセスは直後に WM_CLOSE で終わる。固まっても 15 秒で先へ進む
    CloseHandle(h);
}

void cleanupUpdateLeftovers() {
    const std::wstring self = selfPath();
    if (self.empty()) return;
    HANDLE th = CreateThread(nullptr, 0, cleanupProc, new std::wstring(self), 0, nullptr);
    if (th) CloseHandle(th);
}

void startBackgroundCheck(HWND notify) {
    const std::string id = kBuildId;
    if (id.empty() || id == "dev") return;  // 開発ビルドは確認しない
    BgArg* a = new BgArg{notify};
    HANDLE th = CreateThread(nullptr, 0, backgroundProc, a, 0, nullptr);
    if (th)
        CloseHandle(th);
    else
        delete a;
}

bool offerUpdate(HWND owner, HWND mainWnd) {
    if (g_busy) return false;
    g_busy = true;
    bool restarted = false;
    if (MessageBoxW(owner, L"新しい版があります。更新しますか？", kMsgTitle, MB_YESNO | MB_ICONQUESTION) == IDYES)
        restarted = performUpdate(owner, mainWnd);
    g_busy = false;
    return restarted;
}

bool manualUpdateCheck(HWND owner, HWND mainWnd) {
    if (g_busy) return false;
    const std::string id = kBuildId;
    if (id.empty() || id == "dev") {
        MessageBoxW(owner, L"開発ビルドのため、更新の確認はできません。", kMsgTitle, MB_OK | MB_ICONINFORMATION);
        return false;
    }
    g_busy = true;
    Check result = Check::Failed;
    runWithProgress(owner, L"更新を確認しています…", [&]() { result = checkRemote(); });
    g_busy = false;
    if (result == Check::Failed) {
        MessageBoxW(owner, L"更新の確認に失敗しました。ネットワークを確認してください。", kMsgTitle, MB_OK | MB_ICONWARNING);
        return false;
    }
    if (result == Check::Latest) {
        MessageBoxW(owner, L"最新の版です。", kMsgTitle, MB_OK | MB_ICONINFORMATION);
        return false;
    }
    return offerUpdate(owner, mainWnd);
}

}  // namespace win
}  // namespace tdos
