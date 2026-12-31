// AiProText UI - shared declarations (MIT licence).
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <cstdint>
#include "ptdoc.hpp"
#include "ptconv.hpp"
#include "ptprint.hpp"
#include "ptspell.hpp"

namespace ui {

// ---- command ids (menus, toolbar, ribbon, keys, ARexx all dispatch through these)
enum Cmd {
    C_NONE = 0,
    C_NEW = 100, C_OPEN, C_SAVE, C_SAVEAS, C_CLOSE, C_QUIT, C_IMPORT, C_EXPORT, C_NEXTDOC, C_PREVDOC,
    C_UNDO, C_REDO, C_CUT, C_COPY, C_PASTE, C_SELALL, C_UNDELETE, C_DELLINE, C_DELEOL, C_DATE, C_TRANSPOSE, C_INSMODE,
    C_BLKMARK, C_BLKCLEAR, C_BLKCOPY, C_BLKMOVE, C_BLKDEL, C_BOX, C_UPPER, C_LOWER, C_TITLE, C_TOGGLECASE,
    C_INDENT, C_OUTDENT, C_SORT, C_NUMBER, C_ADDCOL,
    C_FIND, C_FINDNEXT, C_FINDPREV, C_REPLACE, C_GOTO, C_PREVPOS, C_SETMARK, C_GOMARK,
    C_FMTPARA, C_FMTALL, C_CENTRE, C_ALEFT, C_ARIGHT, C_JUSTIFY, C_WRAP, C_STRIP, C_TABS,
    C_BOLD, C_ITALIC, C_UNDER,
    C_SPELL, C_SPELLWORD, C_THES, C_COUNT, C_CALC, C_AUTOCORR, C_LIVESPELL, C_RECORD, C_PLAY, C_RUNREXX, C_CMDLINE,
    C_PAGESETUP, C_INSCMD, C_PREVIEW, C_PRINT, C_PRINTIMG, C_EXPPDF, C_EXPPS, C_PRINTSETUP,
    C_CHARSET, C_EOL,
    C_HELP, C_REXXHELP, C_ABOUT, C_MERGE,
    C_SPLIT, C_SWITCHPANE, C_RULER, C_FONT, C_SYNTAX, C_AUTOINDENT, C_STATS,
    C_SYN0 = 300, C_SYN1, C_SYN2, C_SYN3, C_SYN4, C_SYN5, C_SYN6, C_SYN7
};

struct DocView {
    std::unique_ptr<pt::Doc> d;
    int top = 0, left = 0;
    pt::PrintSettings ps;
    std::string syn;                  // syntax language id ("" = plain text)
    std::string synLang;              // language the cached states belong to
    std::string saveFmt;              // rtf/doc/html/md when the file came from a rich format ("" = text)
    int fontSize = 16;                // editor cell height in pixels (12..32)
    bool fontBold = false;
    bool lossyWarned = false;
    std::vector<int> synState;        // per-line highlight state cache
    size_t synKey = 0; int synValid = 0;
};

struct Fld {
    enum T { TEXT, CHECK, CHOICE, LABEL } t = LABEL;
    std::string label, val;
    bool on = false;
    std::vector<std::string> ch;
    int sel = 0;
    static Fld Text(const std::string& l, const std::string& v) { Fld f; f.t = TEXT; f.label = l; f.val = v; return f; }
    static Fld Check(const std::string& l, bool on) { Fld f; f.t = CHECK; f.label = l; f.on = on; return f; }
    static Fld Choice(const std::string& l, const std::vector<std::string>& c, int s = 0) { Fld f; f.t = CHOICE; f.label = l; f.ch = c; f.sel = s; return f; }
    static Fld Label(const std::string& l) { Fld f; f.t = LABEL; f.label = l; return f; }
};

} // namespace ui
