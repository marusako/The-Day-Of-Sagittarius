#pragma once
#include "app.h"

namespace tdos {
namespace win {

// 更新確認の結果（バックグラウンド）を UI スレッドへ知らせる独自メッセージ。新しい版があるときだけ届く。
constexpr UINT kMsgUpdateAvailable = WM_APP + 1;
// 入れ替えと新しい版の起動が済み、このプロセスを確認なしで終了してよいときに届く。
constexpr UINT kMsgUpdateQuit = WM_APP + 2;

// 更新で起動された新しい版が、古いプロセスの終了を待つ（窓を作る前に呼ぶ。引数が無ければ何もしない）。
void waitForPreviousInstance();

// 前回の更新の残り（入れ替え前の exe・取得した zip・一時フォルダ。旧版の名前のものも）を消す。起動時に呼ぶ。
void cleanupUpdateLeftovers();

// 起動時の確認。別スレッドで確認し、新しい版があれば notify へ kMsgUpdateAvailable を送る。
// 失敗・最新・開発ビルドのときは何もしない。
void startBackgroundCheck(HWND notify);

// 「更新しますか？」を出し、はいなら取得・検証・入れ替え・再起動までする。
// 成功して再起動したら mainWnd へ kMsgUpdateQuit を送り true を返す。
bool offerUpdate(HWND owner, HWND mainWnd);

// 手動確認（設定の「更新を確認」）。最新・失敗はメッセージを出し、新しい版があれば offerUpdate と同じ流れ。
// 再起動したら true。
bool manualUpdateCheck(HWND owner, HWND mainWnd);

}  // namespace win
}  // namespace tdos
