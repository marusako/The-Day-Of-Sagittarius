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

#include <vector>

namespace tdos {
namespace win {

// DLGTEMPLATE をメモリ上に組み立てるための小道具。すべて WORD 単位で積む。
class TemplateBuilder {
public:
    void word(unsigned v) { buf_.push_back(static_cast<WORD>(v & 0xFFFFu)); }
    void dword(DWORD v) {
        word(v & 0xFFFFu);
        word((v >> 16) & 0xFFFFu);
    }
    void str(const wchar_t* s) {
        for (; *s; ++s) word(static_cast<unsigned>(*s));
        word(0);
    }
    void alignDword() {
        if (buf_.size() % 2 != 0) word(0);
    }
    void item(DWORD style, int x, int y, int cx, int cy, int id, unsigned classAtom, const wchar_t* title) {
        alignDword();
        dword(style | WS_CHILD | WS_VISIBLE);
        dword(0);
        word(static_cast<unsigned>(x));
        word(static_cast<unsigned>(y));
        word(static_cast<unsigned>(cx));
        word(static_cast<unsigned>(cy));
        word(static_cast<unsigned>(id));
        word(0xFFFFu);
        word(classAtom);
        str(title);
        word(0);  // 作成データなし
    }
    const DLGTEMPLATE* data() const { return reinterpret_cast<const DLGTEMPLATE*>(buf_.data()); }

private:
    std::vector<WORD> buf_;
};

}  // namespace win
}  // namespace tdos
