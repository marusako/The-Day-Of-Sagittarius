"""ゲームの設定画面の説明（src/win/settings_dialog.cpp の kGameDescription）から、配布 zip に入れる assets/操作方法.txt を作る。

使い方: python3 tools/make_manual.py
説明の文を変えたら、これを実行して assets/操作方法.txt を作り直す（配布の zip に同梱される）。
"""
import re

HEAD = """TDOS 操作方法
=================
非公式のファンメイド作品です。

【遊び方】
1. TDOS.exe（alpha 版は TDOS-alpha.exe）を起動して、タイトルの START を押します。
2. 出撃準備で、人数・CPU のレベル・能力配分（速度・防御・攻撃）を決めて「出撃」を押します。
3. 対戦中のメニューで、セーブ・ロード・設定（キー配置・音量）・ウィンドウ（フルスクリーン）を使えます。
4. （β版のみ）感想・意見は、タイトル右下の「感想・意見」ボタン（またはヘルプメニュー）から送れます（GitHub のアカウントが必要です）。

以下は、ゲームの設定画面にも出る説明と同じ内容です。

"""


def main():
    s = open("src/win/settings_dialog.cpp", encoding="utf-8").read()
    a = s.index("const wchar_t kGameDescription[] =")
    b = s.index(";\n", a)
    lines = re.findall(r'L"(.*?)\\r\\n"', s[a:b])
    text = HEAD + "\n".join(lines) + "\n"
    with open("assets/操作方法.txt", "w", encoding="utf-8-sig", newline="") as f:  # メモ帳で文字化けしないよう BOM つき・CRLF
        f.write(text.replace("\n", "\r\n"))


if __name__ == "__main__":
    main()
