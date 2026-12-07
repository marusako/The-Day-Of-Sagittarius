"""Google Drive で配るときに添える説明（Drive 配布用の txt）を作る。ゲームの説明は、設定画面（src/win/settings_dialog.cpp の kGameDescription）と同じ内容。

使い方: python3 tools/make_manual.py
できるもの: docs/Drive配布用_操作方法.txt（Drive に TDOS.zip と一緒にアップロードする。配布 zip の中には入れない）
説明の文を変えたら、これを実行して作り直す。
"""
import re

HEAD = """TDOS（β版）の遊び方
=====================
非公式のファンメイド作品です。

【はじめかた】
1. TDOS.zip を右クリックして「すべて展開」し、中の TDOS-β.exe をダブルクリックします。
   （初めて起動するときに Windows の「PC が保護されました」という画面が出たら、「詳細情報」→「実行」を押してください。）
2. タイトルの START を押して、出撃準備で人数・CPU のレベル・能力配分（速度・防御・攻撃）を決め、「出撃」を押します。
3. 対戦中のメニューで、セーブ・ロード・設定（キー配置・音量）・ウィンドウ（フルスクリーン）を使えます。

【アップデート】
・ゲームを起動すると、新しい版がないか自動で確認します。新しい版があれば「更新しますか？」と出るので、「はい」を押すと自動で入れ替わります（GitHub のアカウントは要りません）。
・この txt（と Drive の zip）は、新しく遊ぶ人に渡すための最初の版です。ゲームの自動更新で最新になるので、Drive の zip が古くても構いません。
・設定画面の「更新を確認」ボタンでも、いつでも確認できます。

【感想・意見】
・この共有フォルダ内のファイル（TDOS.zip やこの txt）に、Google Drive のコメント機能で書いてください。
  （ファイルを右クリック →「コメントを追加」、または開いて右上のコメントのボタンから書けます。）
・気になった点（効果音・円や見た目・火力・速度・操作・CPU の強さ・不具合）が分かるように書いてもらえると助かります。
・名前・学校・メールアドレスなどの個人情報は書かないでください。

以下は、ゲームの設定画面にも出る説明と同じ内容です。

"""


def main():
    s = open("src/win/settings_dialog.cpp", encoding="utf-8").read()
    a = s.index("const wchar_t kGameDescription[] =")
    b = s.index(";\n", a)
    lines = re.findall(r'L"(.*?)\\r\\n"', s[a:b])
    text = HEAD + "\n".join(lines) + "\n"
    with open("docs/Drive配布用_操作方法.txt", "w", encoding="utf-8-sig", newline="") as f:  # メモ帳で文字化けしないよう BOM つき・CRLF
        f.write(text.replace("\n", "\r\n"))


if __name__ == "__main__":
    main()
