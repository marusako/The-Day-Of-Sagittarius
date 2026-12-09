#pragma once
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

#include <string>

namespace tdos {
namespace win {

// チャット入力ウィンドウ（モーダル。長門モードのコマンド窓と同じ作り）。Enter で送信、Esc で取り消し。
// Enter で閉じたら true（out に入力した文字）。Esc・×で閉じたら false。空のまま Enter でも false（取り消し）。
// モーダルの間も、親ウィンドウのタイマー（対戦の進行）は動き続ける。
bool showChatWindow(HWND owner, std::wstring& out);
// 開いているチャット窓を、取り消しとして閉じる（決着・画面の切り替えのとき。なければ何もしない）。
void closeChatWindow();

}  // namespace win
}  // namespace tdos
