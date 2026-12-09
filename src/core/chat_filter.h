#pragma once
// 計画 78: チャットの不適切な単語を * で隠す。
#include <string>

namespace tdos {

// 登録語（英字は大文字小文字を区別せず、ひらがなとカタカナは同じ扱い、部分一致）を、同じコードポイント数の * に置き換える。
// 不正な UTF-8 のバイトはそのまま残す。
std::string maskBadWords(const std::string& utf8);

}  // namespace tdos
