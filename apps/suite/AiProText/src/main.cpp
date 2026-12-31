// AiProText - ProText-style editor for AmI x64 (AmigaOS68k, MC68060). MIT licence.
// Inspired by Arnor's freeware Protext (manuals at aptanet.org). No Arnor code is used.
// Platform: framebuffer window + native window menus, toolbar (tooltips) and ribbon.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>
#include <algorithm>
#include <sys/time.h>
#include <sys/stat.h>
#include <strings.h>

#include "amigaos68k/amiga_lvo.h"
#include "bp_font_cp437.h"
#include "ptui.hpp"
#include "ptsyntax.hpp"
#include "ptfont.hpp"
#include <unordered_map>
#include <functional>

using namespace pt;
using namespace ui;

// ============================================================== state
namespace {

const int TAB_H = 20, RUL_H = 20, STAT_H = 38, SB_W = 14, PADX = 6, CW = 8, CH = 16;
int EW = 8, EH = 16;   // editor cell size (per document font size)
const uint32_t COL_BG = 0xFF0B1E3F, COL_FG = 0xFFE8EEF8, COL_CMD = 0xFF6FD0FF, COL_RULER = 0xFF7CFF9A,
               COL_SEL = 0xFF2F6FDB, COL_BLK = 0xFF7A3FB0, COL_CUR = 0xFFFFD060, COL_BAD = 0xFFFF5050,
               COL_BAR = 0xFF1B2E57, COL_BAR2 = 0xFF28427C, COL_DIM = 0xFF7F93B8, COL_STYLE = 0xFFB89AFF, COL_BADTXT = 0xFFFF4040;

struct Macro { std::vector<std::string> steps; };

struct App {
    int win = -1, W = 980, H = 600;
    std::vector<uint32_t> fb;
    std::vector<DocView> docs;
    int cur = 0;
    Speller spell; AutoCorrect ac; Glossary gl; Thesaurus th;
    FindOpts fo; std::string findS, replS;
    bool running = true, dirty = true;
    bool autoCorrect = true, liveSpell = true, dragging = false;
    SyntaxManager syn; bool split = false, activeBottom = false, ruler = true, autoIndent = true;
    struct { int doc = -1, top = 0, left = 0; } other;
    std::unordered_map<std::string, bool> spCache;
    bool cntPending = false;
    struct Cnt { size_t key = 0; long at = 0; int line = -1, words = 0, paras = 0, letters = 0, pages = 1, curPage = 1, nonCmdLines = 0; std::vector<int> pageOfLine; } cnt;
    std::string lastDedent;
    bool recording = false; Macro macro; bool playing = false;
    std::string status = "Welcome to AiProText. F1 = help.";
    std::string lastRexx;
    int rexxH = -1; char rexxPort[64] = "";
    // preview
    bool preview = false; int pvPage = 0; int pvZoom = 100; Layout pvLay;
    long lastClickMs = 0; int clickCount = 0; int lastClickX = -1, lastClickY = -1;
    time_t lastSave = 0; time_t lastAuto = 0;
    int dictLoaded = 0;
    DocView& dv() { return docs[cur]; }
    Doc& d() { return *docs[cur].d; }
} A;

long nowMs() { struct timeval tv; gettimeofday(&tv, nullptr); static time_t base = 0; if (!base) base = tv.tv_sec; return (long)(tv.tv_sec - base) * 1000L + tv.tv_usec / 1000; }

// ============================================================== drawing
inline void px(int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < A.W && y < A.H) A.fb[(size_t)y * A.W + x] = c; }
void rect(int x, int y, int w, int h, uint32_t c) {
    int x0 = std::max(x, 0), y0 = std::max(y, 0), x1 = std::min(x + w, A.W), y1 = std::min(y + h, A.H);
    for (int j = y0; j < y1; j++) { uint32_t* p = &A.fb[(size_t)j * A.W]; for (int i = x0; i < x1; i++) p[i] = c; }
}
void frame(int x, int y, int w, int h, uint32_t c) { rect(x, y, w, 1, c); rect(x, y + h - 1, w, 1, c); rect(x, y, 1, h, c); rect(x + w - 1, y, 1, h, c); }

// Latin-1 -> displayable CP437-ish glyph (accents folded to base letters when the font lacks them)
uint8_t mapCh(unsigned char c) {
    if (c >= 0x20 && c < 0x7F) return c;
    static const char* fold = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    if (c >= 0xC0) return (uint8_t)fold[c - 0xC0];
    if (c == 0xA3) return 0x9C;
    if (c == 0xA9 || c == 0xAE) return 'c';
    if (c == 0xA0) return ' ';
    return '?';
}

// Render 8x16 glyph rows including Latin-1 accented characters (0xA0..0xFF)
void glyphRows(uint8_t c, uint8_t rows[16]) {
    if (c < 0x80) { bp_glyph_rows(c < 0x20 ? (uint8_t)' ' : c, rows); return; }
    if (c == 0xA0) { memset(rows, 0, 16); return; }
    if (c == 0xA3) { static const uint8_t r[16]={0,0,0x3c,0x66,0x60,0x60,0xf8,0x60,0x60,0x60,0x60,0xfe,0,0,0,0}; memcpy(rows,r,16); return; }
    if (c == 0xB0) { static const uint8_t r[16]={0,0x18,0x24,0x24,0x18,0,0,0,0,0,0,0,0,0,0,0}; memcpy(rows,r,16); return; }
    if (c == 0xDF) { bp_glyph_rows('B', rows); return; }
    uint8_t base = mapCh(c);
    // dotless i for accented lowercase i
    if (c >= 0xEC && c <= 0xEF) { static const uint8_t r[16]={0,0,0,0,0,0x38,0x18,0x18,0x18,0x18,0x18,0x3c,0,0,0,0}; memcpy(rows,r,16); }
    else bp_glyph_rows(base, rows);
    bool up = (c >= 0xC0 && c <= 0xDD);
    int r1 = up ? 0 : 1, r2 = up ? 1 : 2;
    // acute: C1 C9 CD D3 DA DD / E1 E9 ED F3 FA FD
    if (c==0xC1||c==0xC9||c==0xCD||c==0xD3||c==0xDA||c==0xDD||c==0xE1||c==0xE9||c==0xED||c==0xF3||c==0xFA||c==0xFD) { rows[r1]|=0x0C; rows[r2]|=0x18; }
    // grave: C0 C8 CC D2 D9 / E0 E8 EC F2 F9
    else if (c==0xC0||c==0xC8||c==0xCC||c==0xD2||c==0xD9||c==0xE0||c==0xE8||c==0xEC||c==0xF2||c==0xF9) { rows[r1]|=0x30; rows[r2]|=0x18; }
    // circumflex: C2 CA CE D4 DB / E2 EA EE F4 FB
    else if (c==0xC2||c==0xCA||c==0xCE||c==0xD4||c==0xDB||c==0xE2||c==0xEA||c==0xEE||c==0xF4||c==0xFB) { rows[r1]|=0x18; rows[r2]|=0x24; }
    // umlaut: C4 CB CF D6 DC / E4 EB EF F6 FC FF
    else if (c==0xC4||c==0xCB||c==0xCF||c==0xD6||c==0xDC||c==0xE4||c==0xEB||c==0xEF||c==0xF6||c==0xFC||c==0xFF) { rows[r2]|=0x66; }
    // tilde: C3 D1 D5 / E3 F1 F5
    else if (c==0xC3||c==0xD1||c==0xD5||c==0xE3||c==0xF1||c==0xF5) { rows[r1]|=0x32; rows[r2]|=0x4C; }
    // ring: C5 / E5
    else if (c==0xC5||c==0xE5) { rows[r1]|=0x18; rows[r1+1]|=0x24; rows[r1+2]|=0x18; }
    // cedilla: C7 / E7
    else if (c==0xC7||c==0xE7) { rows[12]|=0x18; rows[13]|=0x0C; rows[14]|=0x38; }
}

void glyph(int x, int y, uint8_t ch, uint32_t fg, bool bold = false, bool ital = false, bool under = false) {
    uint8_t rows[16]; glyphRows(ch, rows);
    for (int r = 0; r < 16; r++) {
        uint8_t b = rows[r]; if (!b && !(under && r == 15)) continue;
        int sh = ital ? (r < 5 ? 2 : r < 11 ? 1 : 0) : 0;
        for (int c = 0; c < 8; c++) {
            if (b & (0x80 >> c)) { px(x + c + sh, y + r, fg); if (bold) px(x + c + sh + 1, y + r, fg); }
        }
        if (under && r == 15) for (int c = 0; c < 8; c++) px(x + c, y + r, fg);
    }
}
void text(int x, int y, const std::string& s, uint32_t fg) {
    for (size_t i = 0; i < s.size(); i++) glyph(x + (int)i * CW, y, (unsigned char)s[i], fg);
}
void textClip(int x, int y, const std::string& s, uint32_t fg, int maxw) {
    for (size_t i = 0; i < s.size() && (int)(i + 1) * CW <= maxw; i++) glyph(x + (int)i * CW, y, (unsigned char)s[i], fg);
}

// ---- editor cell geometry (per document font size; dialogs keep the fixed CW x CH UI font)
void applyFont(const DocView& v) { int s = v.fontSize; if (s < 8) s = 8; if (s > 48) s = 48; EH = s; EW = std::max(4, s / 2); }

struct Geom { int y, h; };
Geom geomFor(bool active) {
    int y0 = TAB_H + (A.ruler ? RUL_H : 0), H = A.H - y0 - STAT_H;
    if (!A.split) return {y0, H};
    const int divH = 5; int top = (H - divH) / 2, bot = H - divH - top;
    bool bottom = active ? A.activeBottom : !A.activeBottom;
    return bottom ? Geom{y0 + top + divH, bot} : Geom{y0, top};
}
int textCols() { applyFont(A.dv()); return std::max(10, (A.W - SB_W - PADX * 2) / EW); }
int textRows() { applyFont(A.dv()); return std::max(3, geomFor(true).h / EH); }

// ============================================================== view helpers
void ensureVisible() {
    DocView& v = A.dv(); Doc& d = *v.d;
    int line = d.lineOf(d.cur), col = d.colOf(d.cur);
    int rows = textRows(), cols = textCols();
    if (line < v.top) v.top = line;
    if (line >= v.top + rows) v.top = line - rows + 1;
    if (col < v.left) v.left = std::max(0, col - 8);
    if (col >= v.left + cols - 1) v.left = col - cols + 10;
    if (v.top < 0) v.top = 0;
    if (v.left < 0) v.left = 0;
}

void setStatus(const std::string& s) { A.status = s; A.dirty = true; }

bool isMisspelled(const std::string& w) {
    if (w.size() < 2 || A.spell.size() == 0) return false;
    auto it = A.spCache.find(w); if (it != A.spCache.end()) return it->second;
    if (A.spCache.size() > 30000) A.spCache.clear();
    bool bad = !A.spell.check(w); A.spCache[w] = bad; return bad;
}

// scaled editor glyph (8x16 Topaz bitmap -> EW x EH, nearest neighbour)
void eglyph(int x, int y, uint8_t ch, uint32_t fg, bool bold, bool ital, bool under) {
    if (EW == 8 && EH == 16) { glyph(x, y, ch, fg, bold, ital, under); return; }
    uint8_t rows[16]; glyphRows(ch, rows);
    for (int dy = 0; dy < EH; dy++) {
        uint8_t b = rows[dy * 16 / EH]; bool ul = under && dy == EH - 1;
        if (!b && !ul) continue;
        int sh = ital ? (dy < EH * 5 / 16 ? EW / 4 : dy < EH * 11 / 16 ? EW / 8 : 0) : 0;
        for (int dx = 0; dx < EW; dx++) {
            if (ul || (b & (0x80 >> (dx * 8 / EW)))) { px(x + dx + sh, y + dy, fg); if (bold) px(x + dx + sh + 1, y + dy, fg); }
        }
    }
}

const uint32_t KIND_COL[T_KINDS] = {COL_FG, 0xFFFFB454, 0xFF5FE0C4, 0xFFA6E36B, 0xFFFF8FD0, 0xFF7F93B8, 0xFFC792EA, 0xFFE8EEF8, 0xFFFFE57F, 0xFFFF7B72};

void ensureSyn(DocView& v, int upTo) {
    Doc& d = *v.d;
    size_t key = d.text.size() * 2654435761u ^ (d.undoStk.size() << 9) ^ (d.redoStk.size() * 31u);
    if (v.synKey != key || v.synLang != v.syn || v.synState.empty()) { v.synState.assign(1, 0); v.synKey = key; v.synLang = v.syn; v.synValid = 0; }
    std::vector<uint8_t> tmp;
    for (int ln = v.synValid; ln < upTo; ln++) {
        int st = v.synState[(size_t)ln];
        A.syn.highlightLine(v.syn, d.lineText(ln), st, tmp);
        if ((int)v.synState.size() == ln + 1) v.synState.push_back(st); else v.synState[(size_t)ln + 1] = st;
    }
    if (upTo > v.synValid) v.synValid = upTo;
}

void drawPane(DocView& v, int top, int left, Geom g, bool active) {
    applyFont(v); Doc& d = *v.d;
    int rows = std::max(1, g.h / EH), cols = std::max(10, (A.W - SB_W - PADX * 2) / EW);
    rect(0, g.y, A.W, g.h, COL_BG);
    int lines = d.lineCount();
    if (top > lines - 1) top = std::max(0, lines - 1);
    bool code = !v.syn.empty();
    if (code) ensureSyn(v, std::min(lines, top + rows));
    bool sb = false, si = false, su = false;
    if (!code) {
        int topStart = d.lineStart(std::min(top, lines - 1));
        for (int i = 0; i < topStart; i++) { char c = d.text[(size_t)i]; if (c == STY_BOLD) sb = !sb; else if (c == STY_ITALIC) si = !si; else if (c == STY_UNDER) su = !su; }
    }
    int sB = -1, sE = -1; bool hasSel = d.hasSel() && !d.boxMode;
    if (hasSel) { sB = d.selB(); sE = d.selE(); }
    int bB = -1, bE = -1; if (!hasSel && d.blkB >= 0 && d.blkE >= 0) { bB = std::min(d.blkB, d.blkE); bE = std::max(d.blkB, d.blkE); }
    int boxL = 0, boxR = 0, boxT = 0, boxBt = 0; bool box = d.boxMode && d.hasSel();
    if (box) {
        int c1 = d.colOf(d.anchor), c2 = d.colOf(d.cur);
        boxL = std::min(c1, c2); boxR = std::max(c1, c2);
        boxT = std::min(d.lineOf(d.anchor), d.lineOf(d.cur)); boxBt = std::max(d.lineOf(d.anchor), d.lineOf(d.cur));
    }
    int curLine = d.lineOf(d.cur), curCol = d.colOf(d.cur);
    std::vector<uint8_t> kinds, bad;
    for (int r = 0; r < rows; r++) {
        int ln = top + r; if (ln >= lines) break;
        int ls = d.lineStart(ln), le = d.lineEnd(ln);
        int y = g.y + r * EH;
        if (y + EH > g.y + g.h) break;
        bool cmdLine = !code && (le > ls && d.text[(size_t)ls] == '>'), ruler = !code && (le > ls && d.text[(size_t)ls] == '<');
        uint32_t base = cmdLine ? COL_CMD : ruler ? COL_RULER : COL_FG;
        std::string lt = d.text.substr((size_t)ls, (size_t)(le - ls));
        kinds.clear(); bad.clear();
        if (code) { int st = v.synState[(size_t)std::min<int>(ln, (int)v.synState.size() - 1)]; A.syn.highlightLine(v.syn, lt, st, kinds); }
        if (A.liveSpell && A.spell.size() && !cmdLine && !ruler) {
            bad.assign(lt.size(), 0);
            size_t i = 0;
            while (i < lt.size()) {
                if (!Doc::isWordCh((unsigned char)lt[i]) || lt[i] == STY_BOLD || lt[i] == STY_ITALIC || lt[i] == STY_UNDER) { i++; continue; }
                size_t s = i; bool dig = false, lower = false;
                while (i < lt.size() && Doc::isWordCh((unsigned char)lt[i])) { unsigned char c = (unsigned char)lt[i]; if (isdigit(c) || c == '_') dig = true; if (islower(c) || c >= 0xDF) lower = true; i++; }
                size_t len = i - s; if (len < 2 || dig || !lower) continue;
                if (code && !(kinds[s] == T_COMMENT || kinds[s] == T_STRING)) continue;
                if (active && ln == curLine) { int cs = d.cur - ls; if (cs >= (int)s && cs <= (int)i) continue; }   // word still being typed
                if (isMisspelled(lt.substr(s, len))) for (size_t k = s; k < i; k++) bad[k] = 1;
            }
        }
        int col = 0;
        for (int o = ls; o <= le; o++) {
            unsigned char c = (o < le) ? (unsigned char)d.text[(size_t)o] : ' ';
            int w = 1;
            if (o < le && c == '\t') w = d.tabWidth - (col % d.tabWidth);
            bool inSel = (o < le) && ((hasSel && o >= sB && o < sE) || (bB >= 0 && o >= bB && o < bE) ||
                                      (box && ln >= boxT && ln <= boxBt && col >= boxL && col < boxR));
            if (o == le && hasSel && le >= sB && le < sE && ln < d.lineOf(sE)) inSel = true;
            if (!code && o < le && (c == STY_BOLD || c == STY_ITALIC || c == STY_UNDER)) {
                if (c == STY_BOLD) sb = !sb; else if (c == STY_ITALIC) si = !si; else su = !su;
                if (col >= left && col < left + cols) { int sx = PADX + (col - left) * EW; rect(sx + EW / 3, y + EH * 3 / 8, 2, EH / 4, COL_STYLE); }
                col++; continue;
            }
            if (col + w > left && col < left + cols) {
                for (int k = 0; k < w; k++) {
                    int cc = col + k; if (cc < left || cc >= left + cols) continue;
                    if (inSel) rect(PADX + (cc - left) * EW, y, EW, EH, (bB >= 0 && !hasSel) ? COL_BLK : COL_SEL);
                }
                if (o < le && c != '\t') {
                    uint32_t fg = base; bool isBad = !bad.empty() && bad[(size_t)(o - ls)];
                    if (isBad) fg = COL_BADTXT; else if (code && (size_t)(o - ls) < kinds.size()) fg = KIND_COL[kinds[(size_t)(o - ls)] % T_KINDS];
                    eglyph(PADX + (col - left) * EW, y, c, fg, sb || v.fontBold, si, su);
                }
            }
            col += w;
        }
        if (active && ln == curLine && curCol >= left && curCol < left + cols) {
            int sx = PADX + (curCol - left) * EW;
            if (d.insertMode) rect(sx, y, 2, EH, COL_CUR); else rect(sx, y + EH - 3, EW, 3, COL_CUR);
        }
    }
    if (!d.programMode && d.rightMargin >= left && d.rightMargin < left + cols) {
        int sx = PADX + (d.rightMargin - left) * EW;
        for (int y = g.y; y < g.y + g.h; y += 4) px(sx, y, 0xFF2C4A82);
    }
    int sbx = A.W - SB_W;
    rect(sbx, g.y, SB_W, g.h, 0xFF14264D);
    int thumbH = std::max(16, g.h * std::min(rows, lines) / std::max(lines, 1));
    int thumbY = g.y + (lines > rows ? (g.h - thumbH) * top / std::max(1, lines - rows) : 0);
    rect(sbx + 2, thumbY, SB_W - 4, thumbH, active ? 0xFF5A82D6 : 0xFF3A4F80);
}

void drawRuler() {
    DocView& v = A.dv(); Doc& d = *v.d; applyFont(v);
    int y = TAB_H, cols = textCols();
    rect(0, y, A.W, RUL_H, 0xFF22376A); rect(0, y + RUL_H - 1, A.W, 1, COL_DIM);
    for (int c = v.left; c <= v.left + cols; c++) {
        int sx = PADX + (c - v.left) * EW;
        bool tab = d.tabWidth > 0 && c > 0 && c % d.tabWidth == 0;
        if (c % 10 == 0) { rect(sx, y + RUL_H - 7, 1, 6, COL_FG); if (c > 0) text(sx + 2, y + 1, std::to_string(c), COL_FG); }
        else if (c % 5 == 0) rect(sx, y + RUL_H - 5, 1, 4, COL_DIM);
        else rect(sx, y + RUL_H - 3, 1, 2, 0xFF55698F);
        if (tab) { rect(sx - 1, y + RUL_H - 6, 3, 5, COL_RULER); }
    }
    if (!d.programMode && d.rightMargin >= v.left && d.rightMargin <= v.left + cols) {
        int sx = PADX + (d.rightMargin - v.left) * EW; rect(sx, y + 1, 2, RUL_H - 2, COL_BAD); rect(sx - 3, y + 1, 4, 2, COL_BAD);
    }
    int cc = d.colOf(d.cur); if (cc >= v.left && cc <= v.left + cols) rect(PADX + (cc - v.left) * EW, y, EW, 2, COL_CUR);
}

void drawTabs() {
    rect(0, 0, A.W, TAB_H, COL_BAR);
    int x = 2;
    for (size_t i = 0; i < A.docs.size(); i++) {
        Doc& d = *A.docs[i].d;
        std::string n = std::to_string(i + 1) + ":" + (d.name.empty() ? "Untitled" : d.name) + (d.dirty ? "*" : "");
        if (n.size() > 18) n = n.substr(0, 17) + "~";
        int w = (int)n.size() * CW + 12;
        if (x + w > A.W) break;
        rect(x, 1, w, TAB_H - 1, (int)i == A.cur ? COL_BG : COL_BAR2);
        text(x + 6, 2, n, (int)i == A.cur ? COL_CUR : COL_FG);
        x += w + 2;
    }
}

// words / paragraphs / letters / pages for the status line (throttled; pagination uses the print layout engine)
void updateCounts(bool force) {
    Doc& d = A.d(); const PrintSettings& ps = A.dv().ps;
    size_t key = d.text.size() * 1000003u + d.undoStk.size() * 131u + d.redoStk.size() * 17u + (size_t)(uintptr_t)&d +
                 (size_t)ps.fontPt * 7 + (size_t)ps.fontFamily * 13 + (size_t)ps.columns * 3 + (size_t)(ps.paperPreset * 5) + (ps.landscape ? 1 : 0) + (size_t)(ps.tm * 100) + (size_t)(ps.bm * 100) + (size_t)(ps.sm * 100);
    int curLine = d.lineOf(d.cur);
    if (!force && key == A.cnt.key && curLine == A.cnt.line) return;
    long t = nowMs();
    if (!force && key != A.cnt.key && t - A.cnt.at < 350) { A.cntPending = true; return; }
    A.cntPending = false; A.cnt.at = t;
    bool code = !A.dv().syn.empty();
    if (key != A.cnt.key || force) {
        A.cnt.key = key; int words = 0, paras = 0, letters = 0, nonCmd = 0; bool inP = false;
        const std::string& s = d.text; size_t p = 0;
        while (p <= s.size()) {
            size_t q = s.find('\n', p); if (q == std::string::npos) q = s.size();
            if (!code && q > p && (s[p] == '>' || s[p] == '<')) { p = q + 1; continue; }
            nonCmd++; bool blank = true, inW = false;
            for (size_t i = p; i < q; i++) {
                unsigned char c = (unsigned char)s[i];
                bool let = isalpha(c) || (c >= 0xC0 && c != 0xD7 && c != 0xF7);
                if (let) letters++;
                bool wc = let || isdigit(c) || (c == '\'' && inW);
                if (wc && !inW) { words++; inW = true; } else if (!wc) inW = false;
                if (c != ' ' && c != '\t' && c != STY_BOLD && c != STY_ITALIC && c != STY_UNDER && c != '\f') blank = false;
            }
            if (blank) inP = false; else if (!inP) { paras++; inP = true; }
            p = q + 1;
        }
        A.cnt.words = words; A.cnt.paras = paras; A.cnt.letters = letters; A.cnt.nonCmdLines = nonCmd;
        Layout L = layoutDocument(d.text, ps);
        A.cnt.pages = std::max<int>(1, (int)L.pages.size());
        A.cnt.pageOfLine.clear(); int flat = 0; for (auto& pg : L.pages) flat += (int)pg.lines.size();
        if (flat == nonCmd) { for (size_t i = 0; i < L.pages.size(); i++) for (size_t k = 0; k < L.pages[i].lines.size(); k++) A.cnt.pageOfLine.push_back((int)i + 1); }
    }
    A.cnt.line = curLine;
    int nb = 0; if (!code) { for (int l = 0; l < curLine; l++) { int ls = d.lineStart(l); if (!(d.lineEnd(l) > ls && (d.text[(size_t)ls] == '>' || d.text[(size_t)ls] == '<'))) nb++; } } else nb = curLine;
    if (!A.cnt.pageOfLine.empty() && nb < (int)A.cnt.pageOfLine.size()) A.cnt.curPage = A.cnt.pageOfLine[(size_t)nb];
    else A.cnt.curPage = std::max(1, std::min(A.cnt.pages, 1 + nb * A.cnt.pages / std::max(1, A.cnt.nonCmdLines)));
}

void drawStatus() {
    int y = A.H - STAT_H;
    rect(0, y, A.W, STAT_H, COL_BAR); rect(0, y, A.W, 1, COL_DIM);
    Doc& d = A.d(); DocView& v = A.dv();
    updateCounts(false);
    char b[240];
    snprintf(b, sizeof b, "L%d/%d C%d  Page %d of %d   Words %d  Paragraphs %d  Letters %d", d.lineOf(d.cur) + 1, d.lineCount(), d.colOf(d.cur) + 1,
             A.cnt.curPage, A.cnt.pages, A.cnt.words, A.cnt.paras, A.cnt.letters);
    text(6, y + 3, b, COL_CUR);
    std::string flags = std::string(d.insertMode ? "INS" : "OVR") + (d.boxMode ? " BOX" : "") + (A.recording ? " REC" : "") + (A.liveSpell ? " SPELL" : "") +
                        (A.split ? " SPLIT" : "") + (v.syn.empty() ? "" : " " + A.syn.name(v.syn)) + " " + d.charset;
    int fx = A.W - (int)flags.size() * CW - 8; if (fx > 6 + (int)strlen(b) * CW + 10) text(fx, y + 3, flags, COL_FG);
    textClip(6, y + 20, A.status, COL_FG, A.W - 12);
}

void renderBase() {
    if (A.fb.size() != (size_t)A.W * A.H) A.fb.assign((size_t)A.W * A.H, COL_BG);
    if (A.split && (A.other.doc < 0 || A.other.doc >= (int)A.docs.size())) A.split = false;
    applyFont(A.dv()); ensureVisible();
    drawTabs(); if (A.ruler) drawRuler();
    Geom ga = geomFor(true);
    drawPane(A.dv(), A.dv().top, A.dv().left, ga, true);
    if (A.split) {
        Geom go = geomFor(false);
        drawPane(A.docs[(size_t)A.other.doc], A.other.top, A.other.left, go, false);
        int dy = A.activeBottom ? go.y + go.h : ga.y + ga.h;
        rect(0, dy, A.W, 5, COL_BAR2); rect(0, dy + 2, A.W, 1, COL_DIM);
        int ay = A.activeBottom ? dy + 5 : dy - 1; rect(0, ay, 4, 1, COL_CUR);
    }
    applyFont(A.dv());
    drawStatus();
}

void present() { if (A.win >= 0) amiga_wb_win_blit(A.win, A.fb.data(), (unsigned long)A.W, (unsigned long)A.H); }

} // namespace

// ============================================================== modal form dialogs
namespace {

void handleResize(const amiga_wb_event_t& ev) {
    if (ev.w >= 200 && ev.h >= 150) { A.W = (int)ev.w; A.H = (int)ev.h; A.fb.assign((size_t)A.W * A.H, COL_BG); A.dirty = true; }
}

std::string clipGet() {
    std::string out; std::vector<char> buf(1 << 20);
    int n = amiga_clip_read_ex(0, 0UL, buf.data(), (unsigned long)buf.size() - 1, AMIGA_CLIPF_UNWRAP_FTXT, nullptr);
    if (n > 0) out.assign(buf.data(), (size_t)n);
    return out;
}
void clipPut(const std::string& s) {
    if (s.empty()) return;
    amiga_clip_write_ex(0, s.data(), (unsigned long)s.size(), AMIGA_CLIPF_WRAP_FTXT, "AiProText");
}

struct FormGeom { int x, y, w, h, rowY0, okX, okY, cX; };

bool runForm(const std::string& title, std::vector<Fld>& f, const char* okLabel = "OK", bool withCancel = true,
             const std::function<std::string(const std::vector<Fld>&)>& previewFn = nullptr, int pvLines = 0) {
    int focus = -1;
    for (size_t i = 0; i < f.size(); i++) if (f[i].t != Fld::LABEL) { focus = (int)i; break; }
    const int RH = 26, LABW = 190, INW = 330;
    for (;;) {
        renderBase();
        int rows = (int)f.size();
        FormGeom g; g.w = LABW + INW + 40; g.h = 44 + rows * RH + 50 + (previewFn ? pvLines * CH + 10 : 0);
        g.x = (A.W - g.w) / 2; g.y = std::max(10, (A.H - g.h) / 2); g.rowY0 = g.y + 36;
        g.okX = g.x + g.w - 200; g.okY = g.y + g.h - 40; g.cX = g.x + g.w - 100;
        // dim background
        for (int j = 0; j < A.H; j += 2) for (int i = 0; i < A.W; i += 2) A.fb[(size_t)j * A.W + i] = (A.fb[(size_t)j * A.W + i] >> 1) & 0xFF7F7F7F;
        rect(g.x, g.y, g.w, g.h, 0xFF1E2F55); frame(g.x, g.y, g.w, g.h, COL_CUR);
        rect(g.x, g.y, g.w, 24, COL_BAR2); text(g.x + 10, g.y + 4, title, COL_CUR);
        for (int i = 0; i < rows; i++) {
            Fld& fl = f[i]; int y = g.rowY0 + i * RH;
            if (fl.t == Fld::LABEL) { text(g.x + 16, y + 4, fl.label, COL_FG); continue; }
            text(g.x + 16, y + 4, fl.label, i == focus ? COL_CUR : COL_FG);
            int ix = g.x + 24 + LABW;
            rect(ix, y, INW, RH - 4, 0xFF0B1E3F); frame(ix, y, INW, RH - 4, i == focus ? COL_CUR : COL_DIM);
            if (fl.t == Fld::TEXT) {
                size_t maxc = (INW - 12) / CW; std::string s = fl.val;
                if (s.size() > maxc - 1) s = s.substr(s.size() - (maxc - 1));
                text(ix + 6, y + 3, s, COL_FG);
                if (i == focus) rect(ix + 6 + (int)s.size() * CW, y + 3, 2, 16, COL_CUR);
            } else if (fl.t == Fld::CHECK) {
                frame(ix + 6, y + 4, 14, 14, COL_FG); if (fl.on) { rect(ix + 9, y + 7, 8, 8, COL_CUR); }
                text(ix + 28, y + 3, fl.on ? "Yes" : "No", COL_FG);
            } else {
                std::string s = fl.ch.empty() ? "" : fl.ch[(size_t)fl.sel % fl.ch.size()];
                textClip(ix + 6, y + 3, "< " + s + " >", COL_FG, INW - 12);
            }
        }
        if (previewFn) {
            int py = g.rowY0 + rows * RH + 4, pw2 = g.w - 32;
            rect(g.x + 16, py, pw2, pvLines * CH + 6, 0xFF0B1E3F); frame(g.x + 16, py, pw2, pvLines * CH + 6, COL_DIM);
            std::string pv = previewFn(f); size_t pp = 0; int maxc = (pw2 - 8) / CW;
            for (int ln = 0; ln < pvLines && pp <= pv.size(); ln++) {
                size_t q = pv.find('\n', pp); if (q == std::string::npos) q = pv.size();
                std::string l = pv.substr(pp, q - pp); if ((int)l.size() > maxc) l.resize((size_t)maxc);
                text(g.x + 20, py + 3 + ln * CH, l, COL_FG); pp = q + 1;
            }
        }
        rect(g.okX, g.okY, 84, 26, COL_BAR2); frame(g.okX, g.okY, 84, 26, COL_CUR); text(g.okX + (84 - (int)strlen(okLabel) * CW) / 2, g.okY + 5, okLabel, COL_FG);
        if (withCancel) { rect(g.cX, g.okY, 84, 26, COL_BAR2); frame(g.cX, g.okY, 84, 26, COL_DIM); text(g.cX + 14, g.okY + 5, "Cancel", COL_FG); }
        present();

        amiga_wb_event_t ev;
        int got = amiga_wb_win_poll_event(A.win, &ev, 100);
        if (got <= 0) continue;
        auto cycle = [&](Fld& fl, int dir) {
            if (fl.t == Fld::CHECK) fl.on = !fl.on;
            else if (fl.t == Fld::CHOICE && !fl.ch.empty()) fl.sel = (fl.sel + dir + (int)fl.ch.size()) % (int)fl.ch.size();
        };
        auto nextFocus = [&](int dir) {
            for (int k = 1; k <= rows; k++) { int j = ((focus + dir * k) % rows + rows) % rows; if (f[j].t != Fld::LABEL) { focus = j; return; } }
        };
        if (ev.type == AMIGA_WB_EV_CLOSE) { A.running = false; return false; }
        if (ev.type == AMIGA_WB_EV_RESIZE) { handleResize(ev); continue; }
        if (ev.type == AMIGA_WB_EV_KEY) {
            unsigned c = ev.code;
            if (c == 0x1B) return false;
            if (c == '\r' || c == '\n') return true;
            if (c == '\t') { nextFocus(1); continue; }
            if (focus < 0) continue;
            Fld& fl = f[focus];
            if (fl.t == Fld::TEXT) {
                if (c == 8 || c == 127) { if (!fl.val.empty()) fl.val.pop_back(); }
                else if (c == 22) { std::string cp = clipGet(); for (char& ch : cp) if (ch == '\n') ch = ' '; fl.val += cp; }
                else if (c == 21) fl.val.clear();
                else if (c >= 32) fl.val += (char)c;
            } else if (c == ' ') cycle(fl, 1);
        } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
            if (ev.code == 0x4D) nextFocus(1); else if (ev.code == 0x4C) nextFocus(-1);
            else if (focus >= 0 && ev.code == 0x4E) cycle(f[focus], 1);
            else if (focus >= 0 && ev.code == 0x4F) cycle(f[focus], -1);
        } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
            int mx = ev.x, my = ev.y;
            if (my >= g.okY && my < g.okY + 26) {
                if (mx >= g.okX && mx < g.okX + 84) return true;
                if (withCancel && mx >= g.cX && mx < g.cX + 84) return false;
            }
            for (int i = 0; i < rows; i++) {
                int y = g.rowY0 + i * RH; int ix = g.x + 24 + LABW;
                if (f[i].t != Fld::LABEL && my >= y && my < y + RH - 4 && mx >= g.x && mx < g.x + g.w) {
                    focus = i;
                    if (f[i].t != Fld::TEXT && mx >= ix) cycle(f[i], (f[i].t == Fld::CHOICE && mx > ix + INW / 2) ? 1 : (f[i].t == Fld::CHOICE ? -1 : 1));
                }
            }
        }
    }
}

void infoBox(const std::string& title, const std::string& body) {
    std::vector<Fld> f; size_t p = 0;
    while (p <= body.size()) {
        size_t q = body.find('\n', p); if (q == std::string::npos) q = body.size();
        f.push_back(Fld::Label(body.substr(p, q - p))); p = q + 1;
        if (f.size() > 24) break;
    }
    runForm(title, f, "OK", false);
}

bool askYesNo(const std::string& title, const std::string& q) {
    std::vector<Fld> f{Fld::Label(q)};
    return runForm(title, f, "Yes", true);
}

} // namespace

// ============================================================== files, conversion, printing
namespace {

bool readAll(const std::string& p, std::string& out) {
    FILE* f = fopen(p.c_str(), "rb"); if (!f) return false;
    out.clear(); char b[8192]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) out.append(b, n);
    fclose(f); return true;
}
bool writeAll(const std::string& p, const std::string& s) {
    FILE* f = fopen(p.c_str(), "wb"); if (!f) return false;
    size_t n = fwrite(s.data(), 1, s.size(), f); fclose(f); return n == s.size();
}
bool dirExists(const char* p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }
std::string baseName(const std::string& p) { size_t k = p.find_last_of("/:"); return k == std::string::npos ? p : p.substr(k + 1); }
std::string tmpDir() { return dirExists("/sys/T") ? "/sys/T" : dirExists("/tmp") ? "/tmp" : "."; }
std::string docDir() { return dirExists("/sys/Documents") ? "/sys/Documents" : dirExists("/sys") ? "/sys" : "."; }

void defaultPrint(PrintSettings& ps) { applyPaper(ps, 0); ps.fontPt = 11; ps.tm = 1.0; ps.bm = 1.0; ps.sm = 1.0; }

DocView& addDoc(const std::string& name) {
    A.docs.emplace_back(); DocView& v = A.docs.back();
    v.d.reset(new Doc()); v.d->name = name; v.d->wordWrap = true; defaultPrint(v.ps);
    return v;
}

std::string lowerExt(const std::string& p) { size_t k = p.rfind('.'); std::string e; if (k != std::string::npos) for (size_t i = k + 1; i < p.size(); i++) e += (char)tolower((unsigned char)p[i]); return e; }

std::string ioTextFor(const Doc& d) {
    std::string t = d.text;
    if (!d.charset.empty() && d.charset != "latin1" && d.charset != "txt") t = convertCharset(t, "latin1", d.charset);
    return applyEol(t, d.lineEnding);
}

bool hasHigh(const std::string& s) { for (unsigned char c : s) if (c >= 0x80) return true; return false; }
bool isRichFmt(const std::string& f) { return f == "rtf" || f == "doc" || f == "html" || f == "md"; }

void setSyntax(DocView& v, const std::string& id) {
    v.syn = A.syn.known(id) ? id : std::string();
    v.synState.clear(); v.synValid = 0; v.synKey = 0;
    Doc& d = *v.d; d.programMode = !v.syn.empty();
    if (d.programMode) { if (d.tabWidth == 8) d.tabWidth = 4; } else if (d.tabWidth == 4) d.tabWidth = 8;
    A.dirty = true;
}

// code-page choice dialog used for import (with live preview) and for Save As
int csIndex(const std::string& id) { const auto& cs = charsets(); for (size_t i = 0; i < cs.size(); i++) if (id == cs[i].id) return (int)i; return 0; }
std::vector<std::string> csLabels() { std::vector<std::string> v; for (auto& c : charsets()) v.push_back(c.label); return v; }

bool openPath(const std::string& path, const std::string& forceFmt = "", bool interactive = false) {
    std::string data;
    if (!readAll(path, data)) { setStatus("Cannot open " + path); return false; }
    std::string fmt = forceFmt.empty() ? detectFormat(path, data) : forceFmt;
    std::string eol = detectEol(data), cs = "latin1", t;
    bool rich = isRichFmt(fmt) || fmt == "ftxt" || fmt == "ws";
    bool csFmt = false; for (auto& c : charsets()) if (fmt == c.id) csFmt = true;
    if (fmt == "txt") fmt = "latin1";
    if (!rich) {
        auto guess = detectCharset(data);
        cs = csFmt ? fmt : (forceFmt.empty() || fmt == "latin1" || fmt == "utf8") ? (guess.empty() ? "latin1" : guess[0].id) : fmt;
        if (fmt == "utf8" && forceFmt.empty() && !guess.empty()) cs = guess[0].id;
        if (forceFmt == "utf8" || forceFmt == "latin1") cs = forceFmt;
        if (hasHigh(data) && interactive && (forceFmt.empty() || forceFmt == "latin1")) {
            std::string note = guess.empty() ? "" : "Best guess: " + guess[0].id + " - " + guess[0].note;
            std::vector<Fld> f{Fld::Label(baseName(path)), Fld::Label(note), Fld::Choice("Code page", csLabels(), csIndex(cs))};
            auto pv = [&](const std::vector<Fld>& ff) { return charsetPreview(data, charsets()[(size_t)ff[2].sel % charsets().size()].id, 420); };
            if (!runForm("Open - choose code page (preview below)", f, "Open", true, pv, 7)) return false;
            cs = charsets()[(size_t)f[2].sel % charsets().size()].id;
        }
        t = convertCharset(data, cs, "latin1");
        if (!hasHigh(data)) cs = (lowerExt(path) == "asc") ? "ascii" : "latin1";
    } else {
        t = importAs(fmt, data);
    }
    DocView* v;
    if (A.docs.size() == 1 && A.d().text.empty() && !A.d().dirty && A.d().path.empty()) v = &A.dv();
    else { if (A.docs.size() >= 36) { setStatus("Maximum of 36 documents open"); return false; } v = &addDoc(""); A.cur = (int)A.docs.size() - 1; }
    v->d->setText(t); v->d->path = path; v->d->name = baseName(path);
    v->d->lineEnding = eol.empty() ? "\n" : eol;
    v->d->charset = cs; v->saveFmt = isRichFmt(fmt) ? fmt : ""; v->lossyWarned = false;
    if (fmt == "ftxt" || fmt == "ws") { v->d->path.clear(); v->d->name += ".txt"; v->d->dirty = true; }
    else v->d->dirty = false;
    v->top = v->left = 0; A.spCache.clear();
    std::string lang = A.syn.detectByFilename(path); setSyntax(*v, lang);
    setStatus("Opened " + baseName(path) + " (" + fmt + (rich ? "" : ", " + cs) + ", " + std::to_string(v->d->text.size()) + " bytes" + (lang.empty() ? "" : ", " + A.syn.name(lang)) + ")");
    return true;
}

bool saveTo(DocView& v, const std::string& path) {
    std::string ext = lowerExt(path), out;
    std::string rf = ext == "rtf" ? "rtf" : ext == "doc" ? "doc" : (ext == "htm" || ext == "html") ? "html" : ext == "md" ? "md" : "";
    if (rf.empty() && !v.saveFmt.empty() && ext != "txt" && ext != "asc") rf = v.saveFmt;
    if (!rf.empty()) {
        if (rf == "doc" && !v.lossyWarned) { v.lossyWarned = true;
            if (!askYesNo("Save as .doc", "Word .doc is written as RTF (opens in Word). Continue?")) return false; }
        out = exportAs(rf, v.d->text, v.d->name, 0); v.saveFmt = rf;
    } else { out = ioTextFor(*v.d); v.saveFmt.clear(); }
    if (!writeAll(path, out)) { setStatus("Save failed: " + path); return false; }
    v.d->path = path; v.d->name = baseName(path); v.d->dirty = false; A.lastSave = time(nullptr);
    setStatus("Saved " + path + (rf.empty() ? " (" + v.d->charset + ")" : " (" + rf + ")")); return true;
}

bool pickOpen(std::string& out) {
    char b[512] = ""; int r = amiga_wb_open_file_dialog("Open document", docDir().c_str(), "#?", b, sizeof b);
    if (r <= 0 && !b[0]) return false; out = b; return !out.empty();
}
bool pickSave(const std::string& title, const std::string& init, std::string& out) {
    char b[512] = ""; int r = amiga_wb_save_file_dialog(title.c_str(), docDir().c_str(), init.c_str(), "#?", b, sizeof b);
    if (r <= 0 && !b[0]) return false; out = b; return !out.empty();
}

bool saveDoc(DocView& v, bool as) {
    std::string p = v.d->path;
    if (as || p.empty()) {
        if (!pickSave("Save document", v.d->name.empty() ? "untitled.txt" : v.d->name, p)) return false;
        std::string ext = lowerExt(p);
        if (ext != "rtf" && ext != "doc" && ext != "htm" && ext != "html" && ext != "md") {
            std::string cs = (ext == "asc") ? "ascii" : v.d->charset.empty() ? "latin1" : v.d->charset;
            int e = v.d->lineEnding == "\r\n" ? 1 : v.d->lineEnding == "\r" ? 2 : 0;
            std::string latin = v.d->text;
            std::vector<Fld> f{Fld::Choice("Code page", csLabels(), csIndex(cs)), Fld::Choice("Line ends", {"LF (Amiga/Unix)", "CRLF (PC)", "CR (Mac classic)"}, e)};
            auto pv = [&](const std::vector<Fld>& ff) { int n = unrepresentableCount(latin, charsets()[(size_t)ff[0].sel % charsets().size()].id);
                return n ? std::to_string(n) + " character(s) cannot be represented and become '?'" : std::string("All characters can be represented."); };
            if (!runForm("Save - choose ASCII / ANSI code page", f, "Save", true, pv, 1)) return false;
            v.d->charset = charsets()[(size_t)f[0].sel % charsets().size()].id;
            v.d->lineEnding = f[1].sel == 1 ? "\r\n" : f[1].sel == 2 ? "\r" : "\n";
        }
    }
    return saveTo(v, p);
}

bool closeDoc(int i) {
    DocView& v = A.docs[(size_t)i];
    if (v.d->dirty && !askYesNo("Close", "'" + (v.d->name.empty() ? std::string("Untitled") : v.d->name) + "' has unsaved changes. Discard?")) return false;
    A.docs.erase(A.docs.begin() + i);
    if (A.other.doc == i) A.other.doc = -1; else if (A.other.doc > i) A.other.doc--;
    if (A.docs.empty()) addDoc("");
    if (A.cur >= (int)A.docs.size()) A.cur = (int)A.docs.size() - 1;
    A.dirty = true; return true;
}

// ---- print
PrintSettings printSettings() {
    PrintSettings ps = A.dv().ps; ps.jobTitle = A.d().name.empty() ? "AiProText" : A.d().name; return ps;
}
std::string includeFile(const std::string& path) { std::string s; if (!readAll(path, s)) return ""; return normalizeEol(s); }

Layout makeLayout() { PrintSettings ps = printSettings(); return layoutDocument(A.d().text, ps); }

bool doPrintText() {
    PrintSettings ps = printSettings(); Layout L = layoutDocument(A.d().text, ps);
    std::string out = renderPlain(L, ps);
    std::string p = tmpDir() + "/aiprotext_job.txt";
    if (!writeAll(p, out)) { setStatus("Cannot write print job"); return false; }
    int rc = amiga_wb_print_file(p.c_str());
    setStatus("Sent " + std::to_string(L.pages.size()) + " page(s) to the printer system (rc=" + std::to_string(rc) + ", PDF if no printer)");
    return true;
}

bool doExportLayout(bool pdf, const std::string& pathIn = "") {
    std::string p = pathIn;
    if (p.empty()) { std::string base = A.d().name; size_t k = base.rfind('.'); if (k != std::string::npos) base.resize(k); if (base.empty()) base = "document";
        if (!pickSave(pdf ? "Export PDF" : "Export PostScript", base + (pdf ? ".pdf" : ".ps"), p)) return false; }
    PrintSettings ps = printSettings(); Layout L = layoutDocument(A.d().text, ps);
    if (!writeAll(p, pdf ? renderPDF(L, ps) : renderPS(L, ps))) { setStatus("Write failed: " + p); return false; }
    setStatus(std::string(pdf ? "PDF" : "PostScript") + " written: " + p + " (" + std::to_string(L.pages.size()) + " pages)");
    return true;
}

// ---- preview
void drawPreview() {
    rect(0, 0, A.W, A.H, 0xFF3A3F4A);
    rect(0, 0, A.W, TAB_H, COL_BAR); 
    const PrintSettings& e = A.pvLay.eff;
    int np = (int)A.pvLay.pages.size();
    if (np == 0) { text(10, 40, "(empty)", COL_FG); return; }
    A.pvPage = std::max(0, std::min(A.pvPage, np - 1));
    const Page& pg = A.pvLay.pages[(size_t)A.pvPage];
    double fit = (A.H - TAB_H - STAT_H - 20) / (e.pageH * 72.0);
    double sc = fit * A.pvZoom / 100.0;
    int pw = (int)(e.pageW * 72 * sc), ph = (int)(e.pageH * 72 * sc);
    int ox = std::max(8, (A.W - pw) / 2), oy = TAB_H + 10;
    rect(ox + 4, oy + 4, pw, ph, 0xFF1C2028); rect(ox, oy, pw, ph, 0xFFFFFFFF);
    // light margin guides
    frame(ox + (int)(pg.lm * 72 * sc), oy + (int)(e.tm * 72 * sc), std::max(1, pw - (int)((pg.lm + e.sm) * 72 * sc)), std::max(1, ph - (int)((e.tm + e.bm) * 72 * sc)), 0xFFE6E9F0);
    double chh = e.fontPt * 1.15 * sc;
    auto drawLine = [&](const std::string& s, double yPt) {
        auto frags = fragmentLine(s, e, A.pvLay.charW);
        for (auto& fr : frags) {
            double xs = ox + (pg.lm * 72 + fr.x) * sc;
            int y0 = oy + (int)(yPt * sc - chh * 0.8);
            for (unsigned char c : fr.text) {
                double adv = glyphWidth(e.fontFamily, fr.b, fr.i, c) / 1000.0 * e.fontPt * sc;
                int x0 = (int)xs; xs += adv;
                int cwI = std::max(1, (int)adv), chI = std::max(2, (int)chh);
                if (c == ' ') { if (fr.u) for (int dx = 0; dx < cwI; dx++) px(x0 + dx, y0 + chI - 1, 0xFF101010); continue; }
                uint8_t rows[16]; glyphRows(c, rows);
                for (int dy = 0; dy < chI; dy++) for (int dx = 0; dx < cwI; dx++) {
                    int sr = dy * 16 / chI, sc8 = dx * 8 / cwI;
                    bool on = rows[sr] & (0x80 >> sc8);
                    if (!on && cwI < 6) { int s2 = std::min(7, sc8 + 1); on = rows[sr] & (0x80 >> s2); }
                    if (on || (fr.u && dy == chI - 1)) { px(x0 + dx, y0 + dy, 0xFF101010); if (fr.b) px(x0 + dx + 1, y0 + dy, 0xFF101010); }
                }
            }
        }
    };
    double y = e.tm * 72 + e.fontPt;
    if (!pg.header.empty()) drawLine(pg.header, e.hm * 72 + e.fontPt);
    for (size_t k = 0; k < pg.lines.size(); k++) { drawLine(pg.lines[k], y); y += pg.lh[k]; }
    double ny = e.pageH * 72 - e.bm * 72 - pg.notes.size() * A.pvLay.lineH;
    for (auto& n : pg.notes) { drawLine(n, ny); ny += A.pvLay.lineH; }
    if (!pg.footer.empty()) drawLine(pg.footer, e.pageH * 72 - e.fm * 72);
    int sy = A.H - STAT_H; rect(0, sy, A.W, STAT_H, COL_BAR);
    char b[200]; snprintf(b, sizeof b, "PREVIEW  Page %d of %d (no. %d)  Zoom %d%%   PgUp/PgDn=page  +/-=zoom  P=print  I=print page image  Esc=close", A.pvPage + 1, np, pg.number, A.pvZoom);
    textClip(6, sy + 2, b, COL_CUR, A.W - 12);
    text(8, 2, "Print preview - " + A.d().name, COL_CUR);
}

void enterPreview() {
    A.pvLay = makeLayout(); A.pvPage = 0; A.pvZoom = 100; A.preview = true; A.dirty = true;
    std::string m; for (auto& s : A.pvLay.messages) m += s + " ";
    setStatus(m.empty() ? "Preview" : m);
}

} // namespace

// ============================================================== commands
namespace {

std::string execLine(const std::string& line, int& rc);
void doCmd(int id);

// ---- calculator (recursive descent)
struct Calc {
    const char* p; bool err = false;
    void ws() { while (*p == ' ') p++; }
    double prim() {
        ws();
        if (*p == '(') { p++; double v = expr(); ws(); if (*p == ')') p++; else err = true; return v; }
        if (*p == '-') { p++; return -prim(); }
        if (*p == '+') { p++; return prim(); }
        if ((*p >= '0' && *p <= '9') || *p == '.') { char* e; double v = strtod(p, &e); p = e; return v; }
        if (!strncasecmp(p, "sqrt", 4)) { p += 4; double v = prim(); if (v < 0) { err = true; return 0; } double x = v > 0 ? v : 0, g = x > 1 ? x / 2 : 1; for (int i = 0; i < 40 && x > 0; i++) g = 0.5 * (g + x / g); return x == 0 ? 0 : g; }
        err = true; return 0;
    }
    double pw() { double b = prim(); ws(); while (*p == '^') { p++; double e = prim(); double r = 1; int n = (int)e; bool neg = n < 0; if (neg) n = -n; for (int i = 0; i < n; i++) r *= b; b = neg ? 1.0 / r : r; ws(); } return b; }
    double term() { double v = pw(); for (;;) { ws(); if (*p == '*') { p++; v *= pw(); } else if (*p == '/') { p++; double d = pw(); if (d == 0) { err = true; return 0; } v /= d; } else if (*p == '%') { p++; double d = pw(); if (d == 0) { err = true; return 0; } v = v - d * (double)(long long)(v / d); } else return v; } }
    double expr() { double v = term(); for (;;) { ws(); if (*p == '+') { p++; v += term(); } else if (*p == '-') { p++; v -= term(); } else return v; } }
};
std::string fmtNum(double v) {
    char b[64]; if (v == (double)(long long)v && v > -1e15 && v < 1e15) snprintf(b, sizeof b, "%lld", (long long)v); else snprintf(b, sizeof b, "%.10g", v); return b;
}

const char* STORED[] = {
    "TM  Top margin", "BM  Bottom margin", "SM  Side margin (both)", "EM  Even-page side margin", "OM  Odd-page side margin", "HM  Header margin", "FM  Footer margin",
    "PL  Page length", "LS  Line spacing", "RJ  Right justify on/off", "LA  Landscape on/off", "CP  Conditional page", "NC  Number of columns",
    "SA  Start numbering at", "PE  Page-number even", "PO  Page-number odd", "PN  Page number", "HE  Header", "FO  Footer", "EH  Even header", "OH  Odd header",
    "EF  Even footer", "OF  Odd footer", "PA  Page throw", "OP  Odd page throw", "EP  Even page throw", "PC  Page columns start", "EC  End columns", "CE  Centre line",
    "FN  Footnote", "IN  Include file", "DM  Display message", "ST  Stop for message", "WT  Wait", "CO  Comment", "DF  Define data file", "RU  Read data record",
    "SV  Set variable", "IF  If", "EL  Else", "EI  End if", "RP  Repeat", "UN  Until", nullptr };

std::vector<std::string> storedChoices() { std::vector<std::string> v; for (int i = 0; STORED[i]; i++) v.push_back(STORED[i]); return v; }

void replaceWordAtCursor(const std::string& w) {
    Doc& d = A.d(); int b = d.wordStartAt(d.cur), e = d.wordEndAt(d.cur);
    d.beginGroup(); d.replaceRange(b, e - b, w); d.cur = b + (int)w.size(); d.endGroup(); d.anchor = -1;
}

bool spellReady() {
    if (A.spell.size() == 0) { setStatus("No dictionary found (English_UK.dict). Install AiWriter or copy a word list to support/Dictionaries."); return false; }
    return true;
}

void spellDoc() {
    if (!spellReady()) return;
    Doc& d = A.d(); int pos = d.cur, n = (int)d.text.size(), fixed = 0, found = 0;
    while (pos < n) {
        while (pos < n && !(isalpha((unsigned char)d.text[pos]) )) pos++;
        int s = pos; while (pos < n && (isalpha((unsigned char)d.text[pos]) || (d.text[pos] == '\'' && pos + 1 < n && isalpha((unsigned char)d.text[pos + 1])))) pos++;
        if (pos <= s) break;
        int ls = d.lineStart(d.lineOf(s)); if (d.text[ls] == '>' ) { pos = d.lineEnd(d.lineOf(s)) + 1; continue; }
        std::string w = d.text.substr(s, pos - s);
        if (A.spell.check(w)) continue;
        found++;
        d.anchor = s; d.cur = pos; renderBase();
        auto sug = A.spell.suggest(w, 8);
        std::vector<Fld> f{Fld::Label("Unknown word: " + w),
                           Fld::Choice("Action", {"Replace", "Ignore", "Ignore all", "Add to dictionary", "Stop"}, sug.empty() ? 1 : 0),
                           Fld::Choice("Suggestions", sug.empty() ? std::vector<std::string>{"(none)"} : sug, 0),
                           Fld::Text("Replace with (optional)", "")};
        if (!runForm("Spell check", f, "Do it", true)) break;
        int act = f[1].sel;
        if (act == 4) break;
        if (act == 2) A.spell.ignore(w);
        else if (act == 3) { A.spell.addWord(w); A.spell.saveUser(tmpDir() + "/aiprotext_user.dic"); }
        else if (act == 0) {
            std::string rep = f[3].val.empty() ? (sug.empty() ? w : sug[(size_t)f[2].sel]) : f[3].val;
            d.beginGroup(); d.replaceRange(s, pos - s, rep); d.endGroup();
            pos = s + (int)rep.size(); n = (int)d.text.size(); fixed++;
        }
        d.cur = pos; d.anchor = -1;
    }
    d.anchor = -1; setStatus("Spell check finished: " + std::to_string(found) + " unknown word(s), " + std::to_string(fixed) + " replaced");
}

void findDialog(bool replace) {
    std::vector<Fld> f;
    f.push_back(Fld::Text("Find", A.findS));
    if (replace) f.push_back(Fld::Text("Replace with", A.replS));
    f.push_back(Fld::Check("Match case", A.fo.matchCase)); f.push_back(Fld::Check("Whole words", A.fo.wholeWord));
    f.push_back(Fld::Check("Wildcards (? and *)", A.fo.wildcards)); f.push_back(Fld::Check("Ignore spacing", A.fo.ignoreSpace));
    f.push_back(Fld::Check("Search backwards", A.fo.backwards));
    if (replace) f.push_back(Fld::Choice("Mode", {"Ask each", "Replace all", "Replace all in block"}, 0));
    if (!runForm(replace ? "Search and replace" : "Search", f, replace ? "Go" : "Find")) return;
    size_t k = 0; A.findS = f[k++].val; if (replace) A.replS = f[k++].val;
    A.fo.matchCase = f[k++].on; A.fo.wholeWord = f[k++].on; A.fo.wildcards = f[k++].on; A.fo.ignoreSpace = f[k++].on; A.fo.backwards = f[k++].on;
    if (A.findS.empty()) return;
    Doc& d = A.d();
    if (!replace) { setStatus(d.find(A.findS, A.fo) ? "Found" : "Not found: " + A.findS); return; }
    int mode = f[k].sel;
    if (mode >= 1) { int n = d.replaceAll(A.findS, A.replS, A.fo, mode == 2); setStatus(std::to_string(n) + " replacement(s)"); return; }
    int n = 0;
    while (d.find(A.findS, A.fo)) {
        renderBase();
        std::vector<Fld> q{Fld::Label("Replace this occurrence?"), Fld::Choice("Action", {"Replace", "Skip", "Replace rest", "Stop"}, 0)};
        if (!runForm("Replace", q, "OK", false)) break;
        int a = q[1].sel; if (a == 3) break;
        if (a == 0 || a == 2) { d.replaceCurrent(A.replS); n++; }
        if (a == 2) { n += d.replaceAll(A.findS, A.replS, A.fo, false); break; }
        if (a == 1) { d.anchor = -1; }
    }
    setStatus(std::to_string(n) + " replacement(s)");
}

void gotoDialog() {
    std::vector<Fld> f{Fld::Choice("Go to", {"Line", "Page", "Column", "Place marker"}, 0), Fld::Text("Number", "")};
    if (!runForm("Go to", f)) return;
    int n = atoi(f[1].val.c_str()); Doc& d = A.d();
    switch (f[0].sel) {
    case 0: d.gotoLine(n); break;
    case 1: { int pg = 1, off = 0; while (pg < n) { size_t q = d.text.find('\f', (size_t)off); if (q == std::string::npos) break; off = (int)q + 1; pg++; } d.moveTo(off, false); break; }
    case 2: d.gotoColumn(n); break;
    default: d.gotoMark(std::max(0, std::min(9, n))); break;
    }
    setStatus("Moved");
}

void markDialog(bool set) {
    std::vector<Fld> f{Fld::Choice(set ? "Set marker" : "Go to marker", {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"}, 0)};
    if (!runForm("Place markers", f)) return;
    if (set) A.d().setMark(f[0].sel); else A.d().gotoMark(f[0].sel);
}

void thesaurusDialog() {
    Doc& d = A.d(); std::string w = d.hasSel() ? d.blockText() : d.wordAt(d.cur);
    if (w.empty()) { setStatus("Put the cursor on a word first"); return; }
    auto syn = A.th.lookup(w);
    if (syn.empty()) { setStatus("No synonyms for '" + w + "'"); return; }
    std::vector<Fld> f{Fld::Label("Synonyms for: " + w), Fld::Choice("Replace with", syn, 0)};
    if (runForm("Thesaurus", f, "Replace")) {
        if (d.hasSel()) { d.beginGroup(); d.deleteBlock(); d.typeString(syn[(size_t)f[1].sel]); d.endGroup(); }
        else replaceWordAtCursor(syn[(size_t)f[1].sel]);
    }
}

void countDialog() {
    Stats s = A.d().stats(A.d().hasSel());
    std::string t = "Characters: " + std::to_string(s.chars) + "\nWords: " + std::to_string(s.words) + "\nLines: " + std::to_string(s.lines) +
                    "\nSentences: " + std::to_string(s.sentences) + "\nParagraphs: " + std::to_string(s.paragraphs) + "\n\nMost used words:";
    int k = 0; for (auto& kv : s.top) { if (k++ >= 8) break; t += "\n  " + kv.first + "  x" + std::to_string(kv.second); }
    infoBox(A.d().hasSel() ? "Word count (selection)" : "Word count", t);
}

void calcDialog() {
    std::string expr;
    if (A.d().hasSel()) expr = A.d().blockText();
    for (;;) {
        std::vector<Fld> f{Fld::Text("Expression", expr), Fld::Choice("Result goes to", {"Show only", "Insert at cursor", "Clipboard"}, 0)};
        if (!runForm("Calculator  ( + - * / % ^ sqrt() )", f, "Calc")) return;
        expr = f[0].val; Calc c; c.p = expr.c_str(); double v = c.expr(); c.ws();
        if (c.err || *c.p) { infoBox("Calculator", "Cannot evaluate: " + expr); continue; }
        std::string r = fmtNum(v);
        if (f[1].sel == 1) A.d().typeString(r); else if (f[1].sel == 2) clipPut(r);
        infoBox("Calculator", expr + " = " + r); return;
    }
}

void pageSetupDialog() {
    PrintSettings& ps = A.dv().ps; Doc& d = A.d();
    auto num = [](double v) { char b[32]; snprintf(b, sizeof b, "%.2f", v); return std::string(b); };
    std::vector<Fld> f{
        Fld::Choice("Paper", {"A4", "Letter", "Legal", "A5"}, ps.paperPreset), Fld::Check("Landscape", ps.landscape),
        Fld::Text("Top margin (inches)", num(ps.tm)), Fld::Text("Bottom margin", num(ps.bm)), Fld::Text("Side margin", num(ps.sm)),
        Fld::Text("Font size (pt)", std::to_string(ps.fontPt)), Fld::Text("Line spacing (1=single)", num(ps.lineSpacing)),
        Fld::Text("Columns", std::to_string(ps.columns)), Fld::Check("Right justify", ps.justify),
        Fld::Text("Header (% = page no.)", ps.header), Fld::Text("Footer (% = page no.)", ps.footer),
        Fld::Text("Copies", std::to_string(ps.copies)), Fld::Text("First page to print", std::to_string(ps.startPage)),
        Fld::Text("Last page (0 = all)", std::to_string(ps.endPage)), Fld::Choice("Print which pages", {"All", "Odd only", "Even only"}, ps.oddOnly ? 1 : ps.evenOnly ? 2 : 0),
        Fld::Check("Roman page numbers", ps.roman), Fld::Check("Widow/orphan control", ps.widowOrphan),
        Fld::Text("Editing right margin (col)", std::to_string(d.rightMargin)), Fld::Check("Word wrap while typing", d.wordWrap)};
    if (!runForm("Page setup / layout options", f)) return;
    size_t k = 0;
    ps.paperPreset = f[k++].sel; bool land = f[k++].on; applyPaper(ps, ps.paperPreset); ps.landscape = land;
    ps.tm = atof(f[k++].val.c_str()); ps.bm = atof(f[k++].val.c_str()); ps.sm = atof(f[k++].val.c_str());
    ps.fontPt = std::max(6, std::min(24, atoi(f[k++].val.c_str()))); ps.lineSpacing = std::max(0.5, atof(f[k++].val.c_str()));
    ps.columns = std::max(1, std::min(6, atoi(f[k++].val.c_str()))); ps.justify = f[k++].on;
    ps.header = f[k++].val; ps.footer = f[k++].val; ps.copies = std::max(1, atoi(f[k++].val.c_str()));
    ps.startPage = std::max(1, atoi(f[k++].val.c_str())); ps.endPage = std::max(0, atoi(f[k++].val.c_str()));
    int w = f[k++].sel; ps.oddOnly = (w == 1); ps.evenOnly = (w == 2);
    ps.roman = f[k++].on; ps.widowOrphan = f[k++].on;
    d.rightMargin = std::max(20, std::min(200, atoi(f[k++].val.c_str()))); d.wordWrap = f[k++].on;
    setStatus("Page setup updated (stored commands in the text override these)");
}

void insertCmdDialog() {
    std::vector<Fld> f{Fld::Choice("Stored command", storedChoices(), 0), Fld::Text("Argument", "")};
    if (!runForm("Insert stored command line", f)) return;
    std::string code = std::string(STORED[f[0].sel]).substr(0, 2);
    Doc& d = A.d(); int ls = d.lineStart(d.lineOf(d.cur));
    std::string line = ">" + code + (f[1].val.empty() ? "" : " " + f[1].val) + "\n";
    d.beginGroup(); d.replaceRange(ls, 0, line); d.cur = ls + (int)line.size(); d.endGroup();
}

void importDialog() {
    std::string p; if (!pickOpen(p)) return;
    std::vector<std::string> names{"Auto detect"}; std::vector<std::string> ids{""};
    for (auto& fi : formats()) if (fi.canImport) { names.push_back(fi.label); ids.push_back(fi.id); }
    std::vector<Fld> f{Fld::Label(baseName(p)), Fld::Choice("Import as", names, 0)};
    if (!runForm("Import / convert", f, "Import")) return;
    openPath(p, ids[(size_t)f[1].sel], ids[(size_t)f[1].sel].empty());
}

void exportDialog() {
    std::vector<std::string> names, ids;
    for (auto& fi : formats()) if (fi.canExport) { names.push_back(fi.label); ids.push_back(fi.id); }
    std::vector<Fld> f{Fld::Choice("Export as", names, 0), Fld::Check("Selection only", A.d().hasSel())};
    if (!runForm("Export / convert", f, "Export")) return;
    std::string id = ids[(size_t)f[0].sel]; std::string ext; for (auto& fi : formats()) if (id == fi.id) ext = fi.ext;
    if (id == "pdf") { doExportLayout(true); return; }
    if (id == "ps") { doExportLayout(false); return; }
    std::string base = A.d().name; size_t k = base.rfind('.'); if (k != std::string::npos) base.resize(k); if (base.empty()) base = "document";
    std::string p; if (!pickSave("Export", base + ext, p)) return;
    std::string src = (f[1].on && A.d().hasSel()) ? A.d().blockText() : A.d().text;
    if (!writeAll(p, exportAs(id, src, A.d().name, 0))) setStatus("Export failed"); else setStatus("Exported " + id + ": " + p);
}

void charsetDialog() {
    Doc& d = A.d(); std::string latin = d.text;
    int e = d.lineEnding == "\r\n" ? 1 : d.lineEnding == "\r" ? 2 : 0;
    std::vector<Fld> f{Fld::Choice("Save file as (code page)", csLabels(), csIndex(d.charset)),
                       Fld::Choice("Line ends", {"LF (Amiga/Unix)", "CRLF (PC)", "CR (Mac classic)"}, e)};
    auto pv = [&](const std::vector<Fld>& ff) { int n = unrepresentableCount(latin, charsets()[(size_t)ff[0].sel % charsets().size()].id);
        return n ? std::to_string(n) + " character(s) cannot be represented and become '?'" : std::string("All characters can be represented."); };
    if (!runForm("Character set (ASCII / ANSI) and line endings", f, "OK", true, pv, 1)) return;
    d.charset = charsets()[(size_t)f[0].sel % charsets().size()].id; d.lineEnding = f[1].sel == 1 ? "\r\n" : f[1].sel == 2 ? "\r" : "\n"; d.dirty = true;
    setStatus("File will be saved as " + d.charset);
}

void fontDialog() {
    DocView& v = A.dv(); PrintSettings& ps = v.ps;
    static const int sizes[] = {12, 14, 16, 20, 24, 32}; int si = 2; for (int i = 0; i < 6; i++) if (sizes[i] == v.fontSize) si = i;
    std::vector<std::string> fam; for (int i = 0; i < FF_COUNT; i++) fam.push_back(fontFamilyLabel(i));
    std::vector<Fld> f{Fld::Label("Screen: one fixed-pitch face (Topaz) for the whole document."),
                       Fld::Choice("Screen size (px)", {"12", "14", "16", "20", "24", "32"}, si), Fld::Check("Screen bold", v.fontBold),
                       Fld::Label("Printing / preview / PDF: one font for the whole document."),
                       Fld::Choice("Print font", fam, std::max(0, std::min(FF_COUNT - 1, ps.fontFamily))), Fld::Text("Print size (pt)", std::to_string(ps.fontPt))};
    if (!runForm("Font", f)) return;
    v.fontSize = sizes[f[1].sel]; v.fontBold = f[2].on; ps.fontFamily = f[4].sel; ps.fontPt = std::max(6, std::min(48, atoi(f[5].val.c_str())));
    A.cnt.key = 0; setStatus(std::string("Font: screen ") + std::to_string(v.fontSize) + "px, print " + fontFamilyName(ps.fontFamily) + " " + std::to_string(ps.fontPt) + "pt");
}

void syntaxDialog() {
    auto ids = A.syn.ids(); std::vector<std::string> names{"Plain text (default)"};
    for (auto& i : ids) names.push_back(A.syn.name(i));
    int sel = 0; for (size_t i = 0; i < ids.size(); i++) if (ids[i] == A.dv().syn) sel = (int)i + 1;
    std::vector<Fld> f{Fld::Choice("Language", names, sel), Fld::Check("Auto indent", A.autoIndent),
                       Fld::Label("Add languages: drop a .syn file into"), Fld::Label("SYS:Apps/AiProText/support/Syntax (docs/SyntaxDefinitions.md)")};
    if (!runForm("Source code syntax highlighting", f)) return;
    setSyntax(A.dv(), f[0].sel == 0 ? std::string() : ids[(size_t)f[0].sel - 1]); A.autoIndent = f[1].on;
    setStatus(A.dv().syn.empty() ? "Plain text mode" : "Syntax: " + A.syn.name(A.dv().syn));
}

void printDialog() {
    PrintSettings& ps = A.dv().ps;
    std::vector<std::string> fam; for (int i = 0; i < FF_COUNT; i++) fam.push_back(fontFamilyLabel(i));
    std::vector<Fld> f{Fld::Choice("Method", {"System printer (plain Courier text)", "System printer (page images, WYSIWYG)", "PDF file (chosen font)", "PostScript file (chosen font)"}, 1),
                       Fld::Choice("Font", fam, std::max(0, std::min(FF_COUNT - 1, ps.fontFamily))), Fld::Text("Size (pt)", std::to_string(ps.fontPt)),
                       Fld::Text("Copies", std::to_string(ps.copies))};
    if (!runForm("Print", f, "Print")) return;
    ps.fontFamily = f[1].sel; ps.fontPt = std::max(6, std::min(48, atoi(f[2].val.c_str()))); ps.copies = std::max(1, atoi(f[3].val.c_str()));
    switch (f[0].sel) {
    case 0: doPrintText(); break;
    case 1: {
        Layout L = makeLayout(); A.pvLay = L; int np = (int)L.pages.size(); bool pv = A.preview; A.preview = true;
        int sent = 0;
        for (int i = 0; i < np; i++) {
            if (i + 1 < ps.startPage || (ps.endPage > 0 && i + 1 > ps.endPage)) continue;
            A.pvPage = i; A.pvZoom = 100; drawPreview(); present();
            for (int c = 0; c < ps.copies; c++) amiga_wb_print_window(A.win, "AiProText page", 0, 0);
            sent++;
        }
        A.preview = pv; setStatus("Sent " + std::to_string(sent) + " page image(s) to the printer system"); break; }
    case 2: doExportLayout(true); break;
    default: doExportLayout(false); break;
    }
}

void splitToggle() {
    if (A.split) { A.split = false; setStatus("Split screen off"); return; }
    A.split = true; A.activeBottom = false;
    A.other.doc = A.docs.size() > 1 ? (A.cur + 1) % (int)A.docs.size() : A.cur;
    A.other.top = A.dv().top; A.other.left = A.dv().left;
    setStatus("Split screen: Ctrl+Tab or click switches pane; open a second file to compare documents");
}
void switchPane() {
    if (!A.split) { setStatus("Split screen is off"); return; }
    int nc = A.other.doc, ot = A.other.top, ol = A.other.left;
    A.other.doc = A.cur; A.other.top = A.dv().top; A.other.left = A.dv().left;
    A.cur = nc; A.dv().top = ot; A.dv().left = ol; A.activeBottom = !A.activeBottom; A.dirty = true;
}

void showHelp() {
    infoBox("AiProText - keys",
        "Arrows move; Shift+arrows select; Ctrl+arrows by word; mouse drag selects;\n"
        "double-click = word, triple-click = line.\n"
        "Ctrl: A select all  B box mode  C copy  D del line  E del to eol  F find\n"
        "  G goto  K clear markers  L previous pos  N new  O open  P print  Q quit\n"
        "  R replace  S save  T transpose  U undelete  V paste  W close  X cut\n"
        "  Y redo  Z undo.   F9 block marker  F10 copy block  Ins/F8 insert/overwrite\n"
        "F1 help  F2 spell word  F3 find next  F4 replace  F5 preview  F6 thesaurus\n"
        "F7 word count  Ctrl+Del delete block.  Ctrl+Tab switch split pane.\n"
        "Ruler: click = right margin, Shift+click = tab width.\n"
        "Menus, toolbar and ribbon cover everything else; ARexx port PROTEXT.");
}
void showRexxHelp() {
    infoBox("ARexx commands (port PROTEXT)",
        "OPEN f  NEW  SAVE  SAVEAS f  CLOSE  QUIT  INSERT t  SETTEXT t  GETTEXT  GETLINE [n]\n"
        "GETCURSOR  SETCURSOR line col  SELECT from to  GETSELECTION  GETWORD  LINES\n"
        "FIND t  REPLACE a TO b  REPLACEALL a TO b  GOTO n  CUT COPY PASTE UNDO REDO\n"
        "FORMAT  UPPER LOWER TITLE  SORT  WORDCOUNT  DOCS  SWITCH n  GETINFO\n"
        "IMPORT fmt path  EXPORT fmt path  PRINT  PREVIEW  EXPORTPDF p  EXPORTPS p\n"
        "SETOPT key val  (rm tm bm sm fontsize paper landscape wrap insert spell autocorrect\n"
        "   fontfamily editorsize syntax autoindent ruler)  SPLIT SWITCHPANE RULER SYNTAX id LOADSYNTAX f\n"
        "AUTOINDENT CODEPAGE cs STATS SETFONT family pt [screenpx]\n"
        "MACRO RECORD|STOP|PLAY  RUNSCRIPT path  MERGE  CMD name  HELP\n"
        "Any menu command name (BOLD, FMTALL, ...) also works.");
}
void showAbout() { showRexxHelp();
    infoBox("About AiProText", "AiProText 1.0 for AmI x64 (MC68060)\nA ProText-style text editor with toolbar, ribbon,\nwindow menus, ARexx, conversion and print layout.\nInspired by Arnor's freeware Protext. MIT licence.");
}

void runMerge() {
    std::vector<std::string> msgs; std::string out = mergeExpand(A.d().text, &msgs);
    DocView& v = addDoc("merged.txt"); A.cur = (int)A.docs.size() - 1; v.d->setText(out); v.d->dirty = true;
    setStatus("Mail merge complete" + (msgs.empty() ? std::string() : ": " + msgs[0]));
}

void runRexxScript() {
    std::string p; char b[512] = ""; amiga_wb_open_file_dialog("Run ARexx script", "/sys/Apps/AiProText/support/ARexx", "#?.rexx", b, sizeof b); p = b;
    if (p.empty()) return;
    char res[512] = ""; int rc = amiga_rexx_exec(p.c_str(), 1, "", res, sizeof res);
    setStatus("ARexx script rc=" + std::to_string(rc) + (res[0] ? std::string(" ") + res : std::string()));
}

void cmdLineDialog() {
    std::vector<Fld> f{Fld::Text("Command", A.lastRexx)};
    if (!runForm("Command line (same commands as ARexx)", f, "Run")) return;
    A.lastRexx = f[0].val; int rc; std::string r = execLine(f[0].val, rc);
    setStatus("RC=" + std::to_string(rc) + (r.empty() ? std::string() : " " + r.substr(0, 120)));
}

void caseSel(int mode) { Doc& d = A.d(); if (d.hasSel() || d.blkB >= 0) d.caseBlock(mode); else d.caseWord(mode == 3 ? 1 : mode == 1 ? 1 : mode == 2 ? 2 : 0); }

void styleToggle(char code) {
    Doc& d = A.d();
    if (d.hasSel()) { int b = d.selB(), e = d.selE(); d.beginGroup(); d.replaceRange(e, 0, std::string(1, code)); d.replaceRange(b, 0, std::string(1, code)); d.endGroup(); d.cur = e + 2; d.anchor = -1; }
    else d.typeChar((unsigned char)code);
}

void doCut(bool del) {
    Doc& d = A.d(); int b, e;
    if (d.boxMode && d.hasSel()) { clipPut(d.boxText()); if (del) d.boxDelete(); d.anchor = -1; return; }
    if (!d.blockRange(b, e)) { setStatus("No block selected"); return; }
    clipPut(d.blockText()); if (del) { d.deleteBlock(); }
    setStatus(del ? "Cut" : "Copied");
}

void doPaste() { std::string s = normalizeEol(clipGet()); if (!s.empty()) A.d().pasteText(s); else setStatus("Clipboard empty"); }

void doCmd(int id) {
    Doc& d = A.d();
    A.dirty = true;
    if (A.recording && !A.playing && id != C_RECORD && id != C_PLAY) A.macro.steps.push_back("CMDID " + std::to_string(id));
    switch (id) {
    case C_NEW: addDoc(""); A.cur = (int)A.docs.size() - 1; setStatus("New document"); break;
    case C_OPEN: { std::string p; if (pickOpen(p)) openPath(p, "", true); break; }
    case C_SAVE: saveDoc(A.dv(), false); break;
    case C_SAVEAS: saveDoc(A.dv(), true); break;
    case C_CLOSE: closeDoc(A.cur); break;
    case C_QUIT: { bool any = false; for (auto& v : A.docs) if (v.d->dirty) any = true;
        if (!any || askYesNo("Quit", "Unsaved changes exist. Quit anyway?")) A.running = false; break; }
    case C_IMPORT: importDialog(); break;
    case C_EXPORT: exportDialog(); break;
    case C_NEXTDOC: A.cur = (A.cur + 1) % (int)A.docs.size(); break;
    case C_PREVDOC: A.cur = (A.cur + (int)A.docs.size() - 1) % (int)A.docs.size(); break;
    case C_UNDO: setStatus(d.undo() ? "Undo" : "Nothing to undo"); break;
    case C_REDO: setStatus(d.redo() ? "Redo" : "Nothing to redo"); break;
    case C_CUT: doCut(true); break;
    case C_COPY: doCut(false); break;
    case C_PASTE: doPaste(); break;
    case C_SELALL: d.selectAll(); break;
    case C_UNDELETE: d.undelete(); break;
    case C_DELLINE: d.delLine(); break;
    case C_DELEOL: d.delToEol(); break;
    case C_TRANSPOSE: d.transpose(); break;
    case C_INSMODE: d.insertMode = !d.insertMode; break;
    case C_DATE: { time_t t = time(nullptr); char b[64]; strftime(b, sizeof b, "%d %B %Y", localtime(&t)); d.typeString(b); break; }
    case C_BLKMARK: d.toggleBlockMarker(); break;
    case C_BLKCLEAR: d.clearBlockMarkers(); d.clearSel(); break;
    case C_BLKCOPY: d.copyBlockHere(); break;
    case C_BLKMOVE: d.moveBlockHere(); break;
    case C_BLKDEL: d.deleteBlock(); break;
    case C_BOX: d.boxMode = !d.boxMode; setStatus(d.boxMode ? "Box (column) mode on" : "Box mode off"); break;
    case C_UPPER: caseSel(1); break; case C_LOWER: caseSel(2); break; case C_TITLE: caseSel(3); break; case C_TOGGLECASE: caseSel(0); break;
    case C_INDENT: d.indentBlock(1); break; case C_OUTDENT: d.indentBlock(-1); break;
    case C_SORT: { std::vector<Fld> f{Fld::Check("Descending", false), Fld::Check("Ignore case", true)}; if (runForm("Sort lines in block", f)) d.sortLines(f[0].on, f[1].on); break; }
    case C_NUMBER: { std::vector<Fld> f{Fld::Choice("Action", {"Number lines", "Remove numbers"}, 0)}; if (runForm("Number lines", f)) d.numberLines(f[0].sel == 0); break; }
    case C_ADDCOL: { bool ok = false; double v = d.addColumn(ok); infoBox("Add column of figures", ok ? "Total = " + fmtNum(v) : "No numbers found in block"); if (ok) clipPut(fmtNum(v)); break; }
    case C_FIND: findDialog(false); break;
    case C_REPLACE: findDialog(true); break;
    case C_FINDNEXT: if (A.findS.empty()) findDialog(false); else { FindOpts o = A.fo; o.backwards = false; setStatus(d.find(A.findS, o) ? "Found" : "Not found: " + A.findS); } break;
    case C_FINDPREV: if (!A.findS.empty()) { FindOpts o = A.fo; o.backwards = true; setStatus(d.find(A.findS, o) ? "Found" : "Not found: " + A.findS); } break;
    case C_GOTO: gotoDialog(); break;
    case C_PREVPOS: d.gotoPrev(); break;
    case C_SETMARK: markDialog(true); break; case C_GOMARK: markDialog(false); break;
    case C_FMTPARA: d.formatParagraph(); break;
    case C_FMTALL: d.formatAll(); break;
    case C_CENTRE: d.centreLine(); break;
    case C_ALEFT: d.alignLine(0); break; case C_ARIGHT: d.alignLine(2); break;
    case C_JUSTIFY: d.justifyParagraph(); break;
    case C_WRAP: d.wordWrap = !d.wordWrap; setStatus(d.wordWrap ? "Word wrap on" : "Word wrap off"); break;
    case C_STRIP: d.stripTrailing(); break;
    case C_TABS: d.expandTabs(); break;
    case C_BOLD: styleToggle(STY_BOLD); break; case C_ITALIC: styleToggle(STY_ITALIC); break; case C_UNDER: styleToggle(STY_UNDER); break;
    case C_SPELL: spellDoc(); A.spCache.clear(); break;
    case C_SPELLWORD: { if (!spellReady()) break; std::string w = d.wordAt(d.cur); if (w.empty()) break;
        if (A.spell.check(w)) { setStatus("'" + w + "' is spelled correctly"); break; }
        auto s = A.spell.suggest(w, 8); if (s.empty()) { setStatus("'" + w + "' unknown, no suggestions"); break; }
        std::vector<Fld> f{Fld::Label("Unknown: " + w), Fld::Choice("Replace with", s, 0)}; if (runForm("Spell word", f, "Replace")) replaceWordAtCursor(s[(size_t)f[1].sel]); break; }
    case C_THES: thesaurusDialog(); break;
    case C_COUNT: countDialog(); break;
    case C_CALC: calcDialog(); break;
    case C_AUTOCORR: A.autoCorrect = !A.autoCorrect; setStatus(A.autoCorrect ? "Auto Correct on" : "Auto Correct off"); break;
    case C_LIVESPELL: A.liveSpell = !A.liveSpell; A.spCache.clear(); if (A.liveSpell) spellReady(); setStatus(A.liveSpell ? "Spell-as-you-type on" : "Spell-as-you-type off"); break;
    case C_RECORD: if (A.recording) { A.recording = false; setStatus("Macro recorded: " + std::to_string(A.macro.steps.size()) + " step(s)"); } else { A.recording = true; A.macro.steps.clear(); setStatus("Recording macro..."); } break;
    case C_PLAY: { A.playing = true; auto steps = A.macro.steps; for (auto& s : steps) { int rc; execLine(s, rc); } A.playing = false; setStatus("Macro played"); break; }
    case C_RUNREXX: runRexxScript(); break;
    case C_CMDLINE: cmdLineDialog(); break;
    case C_PAGESETUP: case C_PRINTSETUP: pageSetupDialog(); break;
    case C_INSCMD: insertCmdDialog(); break;
    case C_PREVIEW: enterPreview(); break;
    case C_PRINT: printDialog(); break;
    case C_PRINTIMG: enterPreview(); renderBase(); drawPreview(); present(); amiga_wb_print_window(A.win, "AiProText page", 0, 0); setStatus("Page image sent to the printer system"); break;
    case C_EXPPDF: doExportLayout(true); break;
    case C_EXPPS: doExportLayout(false); break;
    case C_CHARSET: case C_EOL: charsetDialog(); break;
    case C_HELP: showHelp(); break;
    case C_REXXHELP: showRexxHelp(); break;
    case C_ABOUT: showAbout(); break;
    case C_MERGE: runMerge(); break;
    case C_SPLIT: splitToggle(); break;
    case C_SWITCHPANE: switchPane(); break;
    case C_RULER: A.ruler = !A.ruler; setStatus(A.ruler ? "Tab ruler on" : "Tab ruler off"); break;
    case C_FONT: fontDialog(); break;
    case C_SYNTAX: syntaxDialog(); break;
    case C_AUTOINDENT: A.autoIndent = !A.autoIndent; setStatus(A.autoIndent ? "Auto indent on" : "Auto indent off"); break;
    case C_STATS: countDialog(); break;
    default:
        if (id >= C_SYN0 && id <= C_SYN7) {
            int k = id - C_SYN0; auto ids = A.syn.ids();
            setSyntax(A.dv(), k == 0 || (size_t)k > ids.size() ? std::string() : ids[(size_t)k - 1]);
            setStatus(A.dv().syn.empty() ? "Plain text mode" : "Syntax: " + A.syn.name(A.dv().syn));
        }
        break;
    }
}

} // namespace

// ============================================================== ARexx / command line
namespace {

struct NameCmd { const char* n; int id; };
const NameCmd NAMES[] = {
    {"NEW", C_NEW}, {"SAVE", C_SAVE}, {"CLOSE", C_CLOSE}, {"QUIT", C_QUIT}, {"NEXTDOC", C_NEXTDOC}, {"PREVDOC", C_PREVDOC},
    {"UNDO", C_UNDO}, {"REDO", C_REDO}, {"CUT", C_CUT}, {"COPY", C_COPY}, {"PASTE", C_PASTE}, {"SELECTALL", C_SELALL}, {"UNDELETE", C_UNDELETE},
    {"DELLINE", C_DELLINE}, {"DELEOL", C_DELEOL}, {"TRANSPOSE", C_TRANSPOSE}, {"INSMODE", C_INSMODE}, {"DATE", C_DATE},
    {"BLKMARK", C_BLKMARK}, {"BLKCLEAR", C_BLKCLEAR}, {"BLKCOPY", C_BLKCOPY}, {"BLKMOVE", C_BLKMOVE}, {"BLKDEL", C_BLKDEL}, {"BOX", C_BOX},
    {"UPPER", C_UPPER}, {"LOWER", C_LOWER}, {"TITLE", C_TITLE}, {"TOGGLECASE", C_TOGGLECASE}, {"INDENT", C_INDENT}, {"OUTDENT", C_OUTDENT},
    {"NUMBER", C_NUMBER}, {"ADDCOL", C_ADDCOL}, {"FINDNEXT", C_FINDNEXT}, {"FINDPREV", C_FINDPREV}, {"PREVPOS", C_PREVPOS},
    {"FMTPARA", C_FMTPARA}, {"FORMAT", C_FMTALL}, {"FMTALL", C_FMTALL}, {"CENTRE", C_CENTRE}, {"CENTER", C_CENTRE}, {"ALIGNLEFT", C_ALEFT}, {"ALIGNRIGHT", C_ARIGHT}, {"JUSTIFY", C_JUSTIFY},
    {"WRAP", C_WRAP}, {"STRIP", C_STRIP}, {"EXPANDTABS", C_TABS}, {"BOLD", C_BOLD}, {"ITALIC", C_ITALIC}, {"UNDERLINE", C_UNDER},
    {"SPELL", C_SPELL}, {"SPELLWORD", C_SPELLWORD}, {"THESAURUS", C_THES}, {"AUTOCORRECT", C_AUTOCORR}, {"LIVESPELL", C_LIVESPELL},
    {"SPLIT", C_SPLIT}, {"SWITCHPANE", C_SWITCHPANE}, {"RULER", C_RULER}, {"FONT", C_FONT}, {"PAGESETUP", C_PAGESETUP}, {"PREVIEW", C_PREVIEW}, {"PRINT", C_PRINT}, {"PRINTIMAGE", C_PRINTIMG}, {"MERGE", C_MERGE}, {"ABOUT", C_ABOUT}, {nullptr, 0}};

std::string unesc(const std::string& s) {
    std::string o; for (size_t i = 0; i < s.size(); i++) { if ((s[i] == '\\' || s[i] == '~') && i + 1 < s.size()) { char c = s[i + 1]; if (c == 'n') { o += '\n'; i++; } else if (c == 't') { o += '\t'; i++; } else if (c == '\\') { o += '\\'; i++; } else if (c == 'x' && i + 3 < s.size() + 0 && isxdigit((unsigned char)s[i + 2]) && isxdigit((unsigned char)s[i + 3])) { o += (char)strtol(s.substr(i + 2, 2).c_str(), nullptr, 16); i += 3; } else o += s[i]; } else o += s[i]; } return o;
}
std::string esc(const std::string& s) { std::string o; for (char c : s) { if (c == '\n') o += "\\n"; else if (c == '\t') o += "\\t"; else if (c == '\\') o += "\\\\"; else o += c; } return o; }
std::string trimS(std::string s) { while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n')) s.pop_back(); size_t k = 0; while (k < s.size() && s[k] == ' ') k++; return s.substr(k); }
std::string unq(std::string s) { s = trimS(s); if (s.size() >= 2 && (s[0] == '"' || s[0] == '\'') && s.back() == s[0]) s = s.substr(1, s.size() - 2); return s; }

std::string execLine(const std::string& lineIn, int& rc) {
    rc = 0; std::string line = trimS(lineIn);
    if (line.empty()) return "";
    size_t sp = line.find(' '); std::string verb = line.substr(0, sp), arg = sp == std::string::npos ? "" : trimS(line.substr(sp + 1));
    for (auto& c : verb) c = (char)toupper((unsigned char)c);
    Doc& d = A.d(); A.dirty = true;
    auto fail = [&](int r, const std::string& m) { rc = r; return m; };
    if (verb == "CMDID") { doCmd(atoi(arg.c_str())); return ""; }
    if (verb == "TYPE") { std::string t = unesc(arg); d.typeString(t); return ""; }
    if (verb == "OPEN") return openPath(unq(arg)) ? "" : fail(10, "cannot open");
    if (verb == "OPENASK") return openPath(unq(arg), "", true) ? "" : fail(10, "cannot open");
    if (verb == "SAVEAS") { if (arg.empty()) return fail(10, "path required"); return saveTo(A.dv(), unq(arg)) ? "" : fail(10, "save failed"); }
    if (verb == "INSERT") { d.typeString(unesc(unq(arg))); return ""; }
    if (verb == "SETTEXT") { d.beginGroup(); d.replaceRange(0, (int)d.text.size(), unesc(unq(arg))); d.endGroup(); d.cur = 0; d.anchor = -1; return ""; }
    if (verb == "GETTEXT") return esc(d.text).substr(0, 4000);
    if (verb == "LINES") return std::to_string(d.lineCount());
    if (verb == "GETLINE") { int n = arg.empty() ? d.lineOf(d.cur) : atoi(arg.c_str()) - 1; if (n < 0 || n >= d.lineCount()) return fail(5, ""); return d.lineText(n); }
    if (verb == "GETCURSOR") return std::to_string(d.lineOf(d.cur) + 1) + " " + std::to_string(d.colOf(d.cur) + 1) + " " + std::to_string(d.cur);
    if (verb == "SETCURSOR") { int l = 1, c = 1; sscanf(arg.c_str(), "%d %d", &l, &c); d.moveTo(d.offAt(std::max(0, l - 1), std::max(0, c - 1)), false); return ""; }
    if (verb == "SELECT") { int a = 0, b = 0; sscanf(arg.c_str(), "%d %d", &a, &b); int n = (int)d.text.size(); a = std::max(0, std::min(a, n)); b = std::max(0, std::min(b, n)); d.anchor = a; d.cur = b; return ""; }
    if (verb == "GETSELECTION") return esc(d.blockText()).substr(0, 4000);
    if (verb == "GETWORD") return d.wordAt(d.cur);
    if (verb == "FIND") { A.findS = unq(arg); return d.find(A.findS, A.fo) ? "" : fail(5, "not found"); }
    if (verb == "REPLACE" || verb == "REPLACEALL") {
        std::string up = arg; for (auto& c : up) c = (char)toupper((unsigned char)c);
        size_t k = up.find(" TO "); if (k == std::string::npos) return fail(10, "syntax: REPLACE a TO b");
        std::string a = unq(arg.substr(0, k)), b = unq(arg.substr(k + 4));
        if (verb == "REPLACEALL") return std::to_string(d.replaceAll(a, b, A.fo, false));
        if (!d.find(a, A.fo)) return fail(5, "not found"); d.replaceCurrent(b); return "";
    }
    if (verb == "GOTO") { d.gotoLine(atoi(arg.c_str())); return ""; }
    if (verb == "SORT") { d.sortLines(arg.find("DESC") != std::string::npos || arg.find("desc") != std::string::npos, true); return ""; }
    if (verb == "WORDCOUNT") { Stats s = d.stats(false); return std::to_string(s.words) + " words " + std::to_string(s.chars) + " chars " + std::to_string(s.lines) + " lines"; }
    if (verb == "DOCS") { std::string r; for (size_t i = 0; i < A.docs.size(); i++) r += std::to_string(i + 1) + "=" + (A.docs[i].d->name.empty() ? "Untitled" : A.docs[i].d->name) + (i + 1 < A.docs.size() ? ";" : ""); return r; }
    if (verb == "SWITCH") { int n = atoi(arg.c_str()) - 1; if (n < 0 || n >= (int)A.docs.size()) return fail(5, "no such doc"); A.cur = n; return ""; }
    if (verb == "GETINFO") { return "name=" + d.name + " path=" + d.path + " dirty=" + (d.dirty ? "1" : "0") + " lines=" + std::to_string(d.lineCount()) + " charset=" + d.charset + " insert=" + (d.insertMode ? "1" : "0") + " syntax=" + A.dv().syn + " split=" + (A.split ? "1" : "0") + " fontfamily=" + fontFamilyName(A.dv().ps.fontFamily) + " fontpt=" + std::to_string(A.dv().ps.fontPt) + " editorsize=" + std::to_string(A.dv().fontSize) + " saveformat=" + A.dv().saveFmt; }
    if (verb == "IMPORT") { size_t k = arg.find(' '); if (k == std::string::npos) return fail(10, "syntax: IMPORT fmt path"); return openPath(unq(arg.substr(k + 1)), arg.substr(0, k)) ? "" : fail(10, "import failed"); }
    if (verb == "EXPORT") { size_t k = arg.find(' '); if (k == std::string::npos) return fail(10, "syntax: EXPORT fmt path"); std::string f = arg.substr(0, k), p = unq(arg.substr(k + 1));
        if (f == "pdf") return doExportLayout(true, p) ? "" : fail(10, "failed"); if (f == "ps") return doExportLayout(false, p) ? "" : fail(10, "failed");
        return writeAll(p, exportAs(f, d.text, d.name, 0)) ? "" : fail(10, "export failed"); }
    if (verb == "EXPORTPDF") return doExportLayout(true, unq(arg)) ? "" : fail(10, "failed");
    if (verb == "EXPORTPS") return doExportLayout(false, unq(arg)) ? "" : fail(10, "failed");
    if (verb == "PAGES") { Layout L = makeLayout(); return std::to_string(L.pages.size()); }
    if (verb == "MACRO") { std::string a = arg; for (auto& c : a) c = (char)toupper((unsigned char)c);
        if (a == "RECORD") { A.recording = true; A.macro.steps.clear(); } else if (a == "STOP") A.recording = false; else if (a == "PLAY") doCmd(C_PLAY); else return fail(10, "RECORD|STOP|PLAY"); return ""; }
    if (verb == "RUNSCRIPT") { char res[256] = ""; int r = amiga_rexx_exec(unq(arg).c_str(), 1, "", res, sizeof res); rc = r; return res; }
    if (verb == "SETOPT") {
        char k[64] = "", v[128] = ""; sscanf(arg.c_str(), "%63s %127s", k, v); std::string key = k; for (auto& c : key) c = (char)tolower((unsigned char)c);
        PrintSettings& ps = A.dv().ps; double n = atof(v); bool on = (v[0] == '1' || !strcasecmp(v, "on") || !strcasecmp(v, "yes"));
        if (key == "rm") d.rightMargin = (int)n; else if (key == "tm") ps.tm = n; else if (key == "bm") ps.bm = n; else if (key == "sm") ps.sm = n;
        else if (key == "fontsize") ps.fontPt = (int)n; else if (key == "paper") { applyPaper(ps, !strcasecmp(v, "letter") ? 1 : !strcasecmp(v, "legal") ? 2 : !strcasecmp(v, "a5") ? 3 : 0); }
        else if (key == "landscape") ps.landscape = on; else if (key == "wrap") d.wordWrap = on; else if (key == "insert") d.insertMode = on;
        else if (key == "fontfamily") ps.fontFamily = (v[0] == 'h' || v[0] == 'H' || v[0] == '1') ? 1 : (v[0] == 't' || v[0] == 'T' || v[0] == '2') ? 2 : 0;
        else if (key == "editorsize") A.dv().fontSize = std::max(12, std::min(32, (int)n)); else if (key == "syntax") setSyntax(A.dv(), (v[0] == '0' || !strcasecmp(v, "plain")) ? std::string() : std::string(v));
        else if (key == "autoindent") A.autoIndent = on; else if (key == "ruler") A.ruler = on;
        else if (key == "spell") { A.liveSpell = on; A.spCache.clear(); } else if (key == "autocorrect") A.autoCorrect = on; else if (key == "justify") ps.justify = on;
        else if (key == "header") ps.header = unq(arg.substr(arg.find(' ') + 1)); else if (key == "footer") ps.footer = unq(arg.substr(arg.find(' ') + 1));
        else return fail(10, "unknown option");
        return ""; }
    if (verb == "SYNTAX") { std::string id = unq(arg); for (auto& c : id) c = (char)tolower((unsigned char)c);
        if (id.empty() || id == "plain" || id == "none") { setSyntax(A.dv(), ""); return ""; }
        if (!A.syn.known(id)) return fail(5, "unknown language; known: " + [&] { std::string r; for (auto& i : A.syn.ids()) r += i + " "; return r; }());
        setSyntax(A.dv(), id); return ""; }
    if (verb == "LOADSYNTAX") { std::string t, err; if (!readAll(unq(arg), t)) return fail(10, "cannot read file"); return A.syn.loadText(t, &err) ? "" : fail(10, err); }
    if (verb == "AUTOINDENT") { std::string a = arg; for (auto& c : a) c = (char)tolower((unsigned char)c); A.autoIndent = a.empty() ? !A.autoIndent : (a == "1" || a == "on" || a == "yes"); return ""; }
    if (verb == "CODEPAGE") { std::string cs = unq(arg); bool ok = false; for (auto& c : charsets()) if (cs == c.id) ok = true; if (!ok) return fail(5, "unknown code page");
        d.charset = cs; d.dirty = true; return ""; }
    if (verb == "STATS") { updateCounts(true); return "words=" + std::to_string(A.cnt.words) + " paragraphs=" + std::to_string(A.cnt.paras) + " letters=" + std::to_string(A.cnt.letters) + " pages=" + std::to_string(A.cnt.pages) + " page=" + std::to_string(A.cnt.curPage); }
    if (verb == "SETFONT") { int fam = 0, pt = 0, scr = 0; char fn[32] = ""; sscanf(arg.c_str(), "%31s %d %d", fn, &pt, &scr); std::string f = fn; for (auto& c : f) c = (char)tolower((unsigned char)c);
        fam = (f[0] == 'h' || f[0] == 's' || f == "1") ? 1 : (f[0] == 't' || f == "2") ? 2 : 0; PrintSettings& p = A.dv().ps; p.fontFamily = fam; if (pt > 0) p.fontPt = std::max(6, std::min(48, pt)); if (scr > 0) A.dv().fontSize = std::max(12, std::min(32, scr)); A.cnt.key = 0; return ""; }
    if (verb == "HELP") return "SPLIT SWITCHPANE RULER SYNTAX LOADSYNTAX AUTOINDENT CODEPAGE STATS SETFONT OPEN NEW SAVE SAVEAS CLOSE QUIT INSERT SETTEXT GETTEXT GETLINE GETCURSOR SETCURSOR SELECT GETSELECTION GETWORD FIND REPLACE REPLACEALL GOTO CUT COPY PASTE UNDO REDO FORMAT UPPER LOWER SORT WORDCOUNT DOCS SWITCH GETINFO IMPORT EXPORT PRINT PREVIEW EXPORTPDF EXPORTPS SETOPT MACRO RUNSCRIPT MERGE PAGES CMD";
    if (verb == "CMD") { size_t k = arg.find(' '); std::string nm = k == std::string::npos ? arg : arg.substr(0, k); return execLine(nm, rc); }
    for (int i = 0; NAMES[i].n; i++) if (verb == NAMES[i].n) { doCmd(NAMES[i].id); return ""; }
    return fail(10, "unknown command " + verb);
}

} // namespace

// ============================================================== window chrome
namespace {

struct MenuItem { const char* label; int cmd; char sc; };
struct MenuDef { const char* title; std::vector<MenuItem> items; };
std::vector<MenuDef> MENUS;
std::vector<std::string> synLabels;   // storage for dynamic Syntax menu labels

// <= 8 titles and <= 48 items in total (platform limits); everything else stays on keys, toolbar, ribbon and ARexx.
void buildMenus() {
    synLabels.clear(); auto ids = A.syn.ids(); synLabels.push_back("Plain text (default)");
    for (size_t i = 0; i < ids.size() && i < 6; i++) synLabels.push_back(A.syn.name(ids[i]));
    MenuDef syn{"Syntax", {}};
    for (size_t i = 0; i < synLabels.size(); i++) syn.items.push_back({synLabels[i].c_str(), (int)(C_SYN0 + i), 0});
    syn.items.push_back({"Other language...", C_SYNTAX, 0}); syn.items.push_back({"Auto indent on/off", C_AUTOINDENT, 0});
    MENUS = {
    {"File", {{"New", C_NEW, 'N'}, {"Open...", C_OPEN, 'O'}, {"Save", C_SAVE, 'S'}, {"Save As...", C_SAVEAS, 'A'}, {"Import / Convert...", C_IMPORT, 'I'}, {"Export / Convert...", C_EXPORT, 'E'}, {"Close document", C_CLOSE, 'W'}, {"Code page...", C_CHARSET, 0}}},
    {"Edit", {{"Undo", C_UNDO, 'Z'}, {"Redo", C_REDO, 'Y'}, {"Cut", C_CUT, 'X'}, {"Copy", C_COPY, 'C'}, {"Paste", C_PASTE, 'V'}, {"Select all", C_SELALL, 0}, {"Undelete", C_UNDELETE, 'U'}, {"Find...", C_FIND, 'F'}, {"Replace...", C_REPLACE, 'R'}, {"Block marker (F9)", C_BLKMARK, 0}, {"Box (column) mode", C_BOX, 'B'}}},
    {"Format", {{"Format paragraph", C_FMTPARA, 'J'}, {"Format whole text", C_FMTALL, 0}, {"Centre line", C_CENTRE, 0}, {"Justify paragraph", C_JUSTIFY, 0}, {"Font...", C_FONT, 0}}},
    {"View", {{"Split screen on/off", C_SPLIT, 0}, {"Switch pane (Ctrl-Tab)", C_SWITCHPANE, 0}, {"Tab ruler on/off", C_RULER, 0}, {"Spell check as you type", C_LIVESPELL, 0}}},
    syn,
    {"Tools", {{"Spell check...", C_SPELL, 0}, {"Thesaurus", C_THES, 0}, {"Word count", C_COUNT, 0}, {"Calculator...", C_CALC, 0}, {"Run ARexx script...", C_RUNREXX, 0}}},
    {"Print", {{"Page setup...", C_PAGESETUP, 0}, {"Insert print command...", C_INSCMD, 0}, {"Print preview (F5)", C_PREVIEW, 0}, {"Print...", C_PRINT, 'P'}}},
    {"Help", {{"Keys and help (F1)", C_HELP, 0}, {"About / ARexx commands", C_ABOUT, 0}}}};
}

void attachMenus() {
    amiga_wb_menu_spec_t ms; memset(&ms, 0, sizeof ms);
    ms.menu_count = (uint32_t)MENUS.size(); int n = 0;
    for (size_t m = 0; m < MENUS.size(); m++) {
        snprintf(ms.menu_titles[m], 24, "%s", MENUS[m].title);
        for (auto& it : MENUS[m].items) {
            ms.items[n].menu_idx = (uint16_t)m; ms.items[n].flags = 0; ms.items[n].shortcut = (uint8_t)it.sc;
            snprintf(ms.items[n].label, 40, "%s", it.label); n++;
        }
    }
    ms.item_count = (uint32_t)n; ms.attach_to_win = 1;
    amiga_wb_win_chrome(A.win, 0, &ms, 1);
}

void attachToolbar() {
    struct T { int id, icon; const char* lbl; const char* tip; };
    static const T t[] = {
        {C_NEW, 1, "New", "New document (Ctrl-N)"}, {C_OPEN, 2, "Open", "Open a document (Ctrl-O)"}, {C_SAVE, 3, "Save", "Save document (Ctrl-S)"},
        {C_PRINT, 4, "Print", "Print the document (Ctrl-P)"}, {C_CUT, 5, "Cut", "Cut selection (Ctrl-X)"}, {C_COPY, 6, "Copy", "Copy selection (Ctrl-C)"},
        {C_PASTE, 7, "Paste", "Paste from clipboard (Ctrl-V)"}, {C_UNDO, 8, "Undo", "Undo last edit (Ctrl-Z)"}, {C_REDO, 9, "Redo", "Redo (Ctrl-Y)"},
        {C_FIND, 10, "Find", "Search for text (Ctrl-F)"}, {C_REPLACE, 11, "Replace", "Search and replace (Ctrl-R)"}, {C_GOTO, 21, "Goto", "Go to line, page or column (Ctrl-G)"},
        {C_SPELL, 15, "Spell", "Spell check the document"}, {C_COUNT, 13, "Count", "Word count and statistics (F7)"}, {C_PREVIEW, 12, "Preview", "Print preview (F5)"},
        {C_PREVDOC, 17, "Prev", "Previous document"}, {C_NEXTDOC, 18, "Next", "Next document"}, {C_HELP, 22, "Help", "Keys and help (F1)"}};
    amiga_wb_tb_strip_spec_t tb; memset(&tb, 0, sizeof tb);
    tb.dock_edge = 0; tb.tile_w = 52; tb.tile_h = 32; tb.pad = 4; tb.gap = 3;
    int n = (int)(sizeof t / sizeof t[0]); tb.count = (uint32_t)n;
    for (int i = 0; i < n; i++) {
        tb.tiles[i].tile_id = (uint16_t)t[i].id; tb.tiles[i].menu_code = 0xFFFF; tb.tiles[i].flags = 0x0010;
        tb.tiles[i].gfx_type = 3; tb.tiles[i].gfx_ptr = (uint32_t)t[i].icon;
        snprintf(tb.tiles[i].label, 24, "%s", t[i].lbl); snprintf(tb.tiles[i].tooltip, 48, "%s", t[i].tip);
    }
    amiga_wb_win_chrome(A.win, 1, &tb, 0);
}

void attachRibbon() {
    amiga_wb_ribbon_spec_t* rb = (amiga_wb_ribbon_spec_t*)calloc(1, sizeof *rb); if (!rb) return;
    rb->dock_edge = 0; rb->mode = 1; rb->display_style = 1; rb->accent_argb = 0xFF4F8FF7U; rb->flags = 0;
    int t = 0, g = 0, it = 0;
    auto RT = [&](int id, const char* l, const char* tip) { rb->tabs[t].tab_id = (uint16_t)id; snprintf(rb->tabs[t].label, 24, "%s", l); snprintf(rb->tabs[t].tooltip, 48, "%s", tip); t++; };
    auto RG = [&](int tab, int gid, const char* l) { rb->groups[g].tab_id = (uint16_t)tab; rb->groups[g].group_id = (uint16_t)gid; snprintf(rb->groups[g].label, 24, "%s", l); g++; };
    // gfx_type 3 = built-in icon id (RBG_BUILTIN); layout 0 = large icon with label
    auto RI = [&](int tab, int gid, int cmd, int icon, const char* l, const char* tip) {
        auto& x = rb->items[it]; x.tab_id = (uint16_t)tab; x.group_id = (uint16_t)gid; x.item_id = (uint16_t)cmd; x.menu_code = 0xFFFF; x.layout = 0; x.gfx_type = 3; x.gfx_ptr = (uint32_t)icon;
        snprintf(x.label, 24, "%s", l); snprintf(x.tooltip, 48, "%s", tip); it++; };
    RT(1, "Home", "File, clipboard and character styles"); RT(2, "Edit", "Search, blocks and case");
    RT(3, "Format", "Paragraph, alignment and font"); RT(4, "View", "Split screen, ruler, syntax colouring");
    RT(5, "Layout", "Page layout, preview and PDF"); RT(6, "Tools", "Spelling, thesaurus, numbers");
    RT(7, "Convert", "Import, export, code pages"); RT(8, "ARexx", "Macros, scripts and command line");
    RG(1, 1, "File"); RG(1, 2, "Clipboard"); RG(1, 3, "Style"); RG(2, 1, "Search"); RG(2, 2, "Block"); RG(2, 3, "Case");
    RG(3, 1, "Paragraph"); RG(3, 2, "Align"); RG(3, 3, "Font"); RG(4, 1, "Window"); RG(4, 2, "Show"); RG(4, 3, "Code");
    RG(5, 1, "Page"); RG(6, 1, "Proofing"); RG(7, 1, "Convert"); RG(8, 1, "Automation");
    RI(1, 1, C_NEW, 1, "New", "New document (Ctrl-N)"); RI(1, 1, C_OPEN, 2, "Open", "Open a document (Ctrl-O)");
    RI(1, 1, C_SAVE, 3, "Save", "Save (Ctrl-S)"); RI(1, 1, C_PRINT, 4, "Print", "Print (Ctrl-P)");
    RI(1, 2, C_CUT, 5, "Cut", "Cut selection"); RI(1, 2, C_COPY, 6, "Copy", "Copy selection"); RI(1, 2, C_PASTE, 7, "Paste", "Paste clipboard text");
    RI(1, 2, C_UNDO, 8, "Undo", "Undo (Ctrl-Z)"); RI(1, 2, C_REDO, 9, "Redo", "Redo (Ctrl-Y)");
    RI(1, 3, C_BOLD, 25, "Bold", "Toggle bold style code"); RI(1, 3, C_ITALIC, 26, "Italic", "Toggle italic style code"); RI(1, 3, C_UNDER, 27, "Underline", "Toggle underline style code");
    RI(2, 1, C_FIND, 10, "Find", "Find text (Ctrl-F)"); RI(2, 1, C_FINDNEXT, 20, "Next", "Find next (F3)"); RI(2, 1, C_REPLACE, 11, "Replace", "Replace text (Ctrl-R)"); RI(2, 1, C_GOTO, 21, "Go to", "Go to line/page/column (Ctrl-G)");
    RI(2, 2, C_BLKMARK, 39, "Marker", "Set/clear block marker (F9)"); RI(2, 2, C_BLKCLEAR, 23, "Clear", "Clear block markers (Ctrl-K)"); RI(2, 2, C_BOX, 37, "Box mode", "Column (box) selection (Ctrl-B)");
    RI(2, 3, C_UPPER, 25, "UPPER", "Block to UPPERCASE"); RI(2, 3, C_LOWER, 26, "lower", "Block to lowercase");
    RI(3, 1, C_FMTPARA, 34, "Paragraph", "Reformat paragraph"); RI(3, 1, C_FMTALL, 33, "All text", "Reformat whole text"); RI(3, 1, C_JUSTIFY, 32, "Justify", "Justify paragraph");
    RI(3, 2, C_ALEFT, 29, "Left", "Align line left"); RI(3, 2, C_CENTRE, 30, "Centre", "Centre line"); RI(3, 2, C_ARIGHT, 31, "Right", "Align line right");
    RI(3, 3, C_FONT, 35, "Font...", "Screen and print font, size");
    RI(4, 1, C_SPLIT, 42, "Split", "Split screen on/off"); RI(4, 1, C_SWITCHPANE, 18, "Switch", "Switch pane (Ctrl-Tab)");
    RI(4, 2, C_RULER, 44, "Ruler", "Tab ruler on/off"); RI(4, 2, C_LIVESPELL, 36, "Live spell", "Red misspelled words while typing");
    RI(4, 3, C_SYNTAX, 33, "Syntax...", "Source code highlighting language"); RI(4, 3, C_AUTOINDENT, 14, "Auto indent", "Auto indent on/off");
    RI(5, 1, C_PAGESETUP, 41, "Page setup", "Paper, margins, columns, header/footer"); RI(5, 1, C_PREVIEW, 11, "Preview", "Print preview (F5)"); RI(5, 1, C_EXPPDF, 38, "PDF", "Export laid-out PDF");
    RI(6, 1, C_SPELL, 43, "Spell", "Spell check document"); RI(6, 1, C_THES, 38, "Thesaurus", "Synonyms for word (F6)"); RI(6, 1, C_COUNT, 40, "Count", "Word count (F7)"); RI(6, 1, C_CALC, 34, "Calc", "Calculator");
    RI(7, 1, C_IMPORT, 2, "Import", "Import doc/RTF/HTML/MD/text"); RI(7, 1, C_EXPORT, 3, "Export", "Export doc/RTF/HTML/MD/text"); RI(7, 1, C_CHARSET, 14, "Code page", "ASCII / ANSI code page, line ends");
    RI(8, 1, C_RUNREXX, 15, "Run script", "Run an ARexx script"); RI(8, 1, C_CMDLINE, 39, "Command", "ARexx-style command line");
    RI(8, 1, C_RECORD, 16, "Record", "Start/stop macro recording"); RI(8, 1, C_PLAY, 15, "Play", "Play recorded macro");
    rb->tab_count = (uint32_t)t; rb->group_count = (uint32_t)g; rb->item_count = (uint32_t)it;
    amiga_wb_win_chrome(A.win, AMIGA_WB_CHROME_SET_RIBBON, rb, 0);
    amiga_wb_win_chrome(A.win, AMIGA_WB_CHROME_RIBBON_TAB, (void*)0, 1UL);
    free(rb);
}

int menuToCmd(uint32_t code) {
    size_t m = code & 0x1F, i = (code >> 5) & 0x3F;
    if (m < MENUS.size() && i < MENUS[m].items.size()) return MENUS[m].items[i].cmd;
    return 0;
}

} // namespace

// ============================================================== input
namespace {

void autoCorrectBefore(unsigned char delim) {
    if (!A.autoCorrect) return;
    Doc& d = A.d(); if (d.programMode || d.hasSel()) return;
    int e = d.cur, s = e; while (s > 0 && Doc::isWordCh((unsigned char)d.text[s - 1])) s--;
    if (s == e) return;
    int ls = d.lineStart(d.lineOf(s)); if (d.text[ls] == '>' || d.text[ls] == '<') return;
    std::string w = d.text.substr(s, e - s), r;
    if (A.ac.lookup(w, r) || AutoCorrect::fixTwoCaps(w, r)) { if (r != w) { d.beginGroup(); d.replaceRange(s, e - s, r); d.endGroup(); d.cur = s + (int)r.size(); } }
    (void)delim;
}

bool glossaryExpand() {
    Doc& d = A.d(); int e = d.cur, s = e; while (s > 0 && Doc::isWordCh((unsigned char)d.text[s - 1])) s--;
    if (s == e) return false; std::string r;
    if (!A.gl.lookup(d.text.substr(s, e - s), r)) return false;
    d.beginGroup(); d.replaceRange(s, e - s, r); d.endGroup(); d.cur = s + (int)r.size(); return true;
}

void recordType(const std::string& s) {
    if (!A.recording || A.playing) return;
    if (!A.macro.steps.empty() && A.macro.steps.back().compare(0, 5, "TYPE ") == 0) A.macro.steps.back() += esc(s);
    else A.macro.steps.push_back("TYPE " + esc(s));
}

void moveSel(bool ext) { if (!ext) A.d().clearSel(); }

void handleKey(unsigned code, unsigned qual) {
    Doc& d = A.d(); A.dirty = true;
    static const int ctrlMap[27] = {0, C_SELALL, C_BOX, C_COPY, C_DELLINE, C_DELEOL, C_FIND, C_GOTO, 0, 0, 0, C_BLKCLEAR, C_PREVPOS, 0, C_NEW, C_OPEN, C_PRINT,
                                    C_CMDLINE, C_REPLACE, C_SAVE, C_TRANSPOSE, C_UNDELETE, C_PASTE, C_CLOSE, C_CUT, C_REDO, C_UNDO};
    if (code == 0x1B) { d.clearSel(); return; }
    if (code == '\t' && (qual & 8)) { switchPane(); return; }
    bool codeMode = !A.dv().syn.empty();
    if (code == '\r' || code == '\n') {
        autoCorrectBefore('\n'); A.lastDedent.clear();
        if (codeMode && d.insertMode) {
            if (d.hasSel()) { d.beginGroup(); d.deleteBlock(); d.endGroup(); }
            int ls = d.lineStart(d.lineOf(d.cur)); std::string before = d.text.substr((size_t)ls, (size_t)(d.cur - ls));
            std::string ind = A.autoIndent ? A.syn.autoIndent(A.dv().syn, before, d.tabWidth, false) : std::string();
            d.anchor = -1; d.beginGroup(); d.replaceRange(d.cur, 0, "\n" + ind); d.cur += 1 + (int)ind.size(); d.endGroup();
        } else d.newline();
        recordType("\n"); return; }
    if (code == 8 || code == 127) { d.backspace(); if (A.recording && !A.playing) A.macro.steps.push_back("CMDID 0"); return; }
    if (code == '\t') { if (!glossaryExpand()) { d.typeChar('\t'); recordType("\t"); } return; }
    if (code >= 1 && code <= 26 && ctrlMap[code]) { doCmd(ctrlMap[code]); return; }
    if (code < 32) return;
    if (code > 255) return;
    unsigned char c = (unsigned char)code;
    if (c == ' ' || c == '.' || c == ',' || c == ';' || c == ':' || c == '!' || c == '?' || c == ')') autoCorrectBefore(c);
    d.typeChar(c); recordType(std::string(1, (char)c));
    if (codeMode && A.autoIndent && c != ' ' && c != '\t') {   // one-level dedent for closers such as } end next
        int ln = d.lineOf(d.cur), ls = d.lineStart(ln); std::string lt = d.text.substr((size_t)ls, (size_t)(d.lineEnd(ln) - ls));
        size_t k = 0; while (k < lt.size() && (lt[k] == ' ' || lt[k] == '\t')) k++;
        std::string key = std::to_string((uintptr_t)&d) + ":" + std::to_string(ln);
        if (k > 0 && key != A.lastDedent && A.syn.dedentLine(A.dv().syn, lt.substr(k))) {
            int rm = lt[0] == '\t' ? 1 : (int)std::min<size_t>((size_t)d.tabWidth, k);
            d.replaceRange(ls, rm, ""); d.cur -= rm; A.lastDedent = key;
        }
    }
    (void)qual;
}

void handleRawKey(unsigned code, unsigned qual) {
    Doc& d = A.d(); bool sh = (qual & 3) != 0, ct = (qual & 8) != 0; A.dirty = true;
    int rows = textRows();
    switch (code) {
    case 0x4F: if (ct) d.wordLeft(sh); else d.left(sh); moveSel(sh); break;
    case 0x4E: if (ct) d.wordRight(sh); else d.right(sh); moveSel(sh); break;
    case 0x4C: if (ct) d.paraPrev(sh); else d.up(sh); moveSel(sh); break;
    case 0x4D: if (ct) d.paraNext(sh); else d.down(sh); moveSel(sh); break;
    case 0x70: if (ct) d.docStart(sh); else d.home(sh); moveSel(sh); break;
    case 0x71: if (ct) d.docEnd(sh); else d.end(sh); moveSel(sh); break;
    case 0x48: d.pageUp(rows - 1, sh); moveSel(sh); break;
    case 0x49: d.pageDown(rows - 1, sh); moveSel(sh); break;
    case 0x46: if (ct) d.deleteBlock(); else if (d.hasSel()) d.deleteBlock(); else d.delChar(); break;
    case 0x47: d.insertMode = !d.insertMode; break;
    case 0x50: doCmd(C_HELP); break;
    case 0x51: doCmd(C_SPELLWORD); break;
    case 0x52: doCmd(C_FINDNEXT); break;
    case 0x53: doCmd(C_REPLACE); break;
    case 0x54: doCmd(C_PREVIEW); break;
    case 0x55: doCmd(C_THES); break;
    case 0x56: doCmd(C_COUNT); break;
    case 0x57: d.insertMode = !d.insertMode; break;
    case 0x58: doCmd(C_BLKMARK); break;
    case 0x59: doCmd(C_BLKCOPY); break;
    case 0x5F: doCmd(C_HELP); break;
    case 0x4B: case 0x6F: doCmd(C_CMDLINE); break;   // F11/F12: command line (ARexx verbs)
    case 0x7A: A.dv().top = std::max(0, A.dv().top - 3); break;
    case 0x7B: A.dv().top = std::min(std::max(0, d.lineCount() - 1), A.dv().top + 3); break;
    default: break;
    }
}

int offsetAtMouse(int x, int y) {
    DocView& v = A.dv(); Doc& d = *v.d; applyFont(v); Geom g = geomFor(true);
    int line = v.top + std::max(0, y - g.y) / EH; line = std::max(0, std::min(line, d.lineCount() - 1));
    int col = v.left + std::max(0, (x - PADX + EW / 2) / EW);
    return d.offAt(line, col);
}

void handleMouseDown(const amiga_wb_event_t& ev) {
    A.dirty = true;
    if (ev.y < TAB_H) {
        int x = 2; for (size_t i = 0; i < A.docs.size(); i++) { Doc& dd = *A.docs[i].d;
            std::string n = std::to_string(i + 1) + ":" + (dd.name.empty() ? "Untitled" : dd.name) + (dd.dirty ? "*" : ""); if (n.size() > 18) n = n.substr(0, 17) + "~";
            int w = (int)n.size() * CW + 12; if (ev.x >= x && ev.x < x + w) { A.cur = (int)i; return; } x += w + 2; }
        return;
    }
    if (ev.y >= A.H - STAT_H) return;
    applyFont(A.dv());
    if (A.ruler && ev.y < TAB_H + RUL_H) {   // ruler: click = right margin, shift+click = tab width
        DocView& v = A.dv(); Doc& d = *v.d; int col = v.left + std::max(0, (ev.x - PADX + EW / 2) / EW);
        if (ev.qual & 3) { d.tabWidth = std::max(2, std::min(16, col)); setStatus("Tab width " + std::to_string(d.tabWidth)); }
        else { d.rightMargin = std::max(20, std::min(200, col)); setStatus("Right margin " + std::to_string(d.rightMargin)); }
        return;
    }
    if (A.split) {   // clicking in the inactive pane makes it active
        Geom ga = geomFor(true), go = geomFor(false);
        if (ev.y >= go.y && ev.y < go.y + go.h) switchPane();
        else if (!(ev.y >= ga.y && ev.y < ga.y + ga.h)) return;   // divider
    }
    Doc& d = A.d(); DocView& v = A.dv(); applyFont(v); Geom g = geomFor(true);
    if (ev.x >= A.W - SB_W) { v.top = std::max(0, (ev.y - g.y) * std::max(0, d.lineCount() - 1) / std::max(1, g.h)); A.dragging = false; return; }
    long t = nowMs();
    bool near = abs(ev.x - A.lastClickX) < 6 && abs(ev.y - A.lastClickY) < 6 && t - A.lastClickMs < 450;
    A.clickCount = near ? A.clickCount + 1 : 1; A.lastClickMs = t; A.lastClickX = ev.x; A.lastClickY = ev.y;
    int off = offsetAtMouse(ev.x, ev.y); bool shift = (ev.qual & 3) != 0;
    if (A.clickCount == 2) { d.moveTo(off, false); d.selectWord(); A.dragging = false; return; }
    if (A.clickCount >= 3) { d.moveTo(off, false); d.selectLine(); A.dragging = false; return; }
    if (shift) d.moveTo(off, true); else d.moveTo(off, false);
    A.dragging = true;
}

void handleMouseMove(const amiga_wb_event_t& ev) {
    if (!A.dragging) return;
    Doc& d = A.d(); DocView& v = A.dv(); applyFont(v); Geom g = geomFor(true);
    if (ev.y < g.y + EH) v.top = std::max(0, v.top - 1);
    else if (ev.y > g.y + g.h - EH) v.top = std::min(d.lineCount() - 1, v.top + 1);
    d.moveTo(offsetAtMouse(ev.x, ev.y), true); A.dirty = true;
}

void previewKey(unsigned code, bool raw) {
    A.dirty = true; int np = (int)A.pvLay.pages.size();
    if (!raw) {
        if (code == 0x1B || code == 'q' || code == 'Q') A.preview = false;
        else if (code == '+' || code == '=') A.pvZoom = std::min(300, A.pvZoom + 25);
        else if (code == '-') A.pvZoom = std::max(50, A.pvZoom - 25);
        else if (code == 'p' || code == 'P') { doPrintText(); }
        else if (code == 'i' || code == 'I') { renderBase(); drawPreview(); present(); amiga_wb_print_window(A.win, "AiProText page", 0, 0); setStatus("Page image sent to printer system"); }
        else if (code == ' ' ) A.pvPage = std::min(np - 1, A.pvPage + 1);
    } else {
        if (code == 0x49 || code == 0x4D || code == 0x4E) A.pvPage = std::min(np - 1, A.pvPage + 1);
        else if (code == 0x48 || code == 0x4C || code == 0x4F) A.pvPage = std::max(0, A.pvPage - 1);
        else if (code == 0x70) A.pvPage = 0; else if (code == 0x71) A.pvPage = np - 1;
    }
}

void autoSave() {
    time_t n = time(nullptr);
    if (n - A.lastAuto < 90) return; A.lastAuto = n;
    for (size_t i = 0; i < A.docs.size(); i++) if (A.docs[i].d->dirty && !A.docs[i].d->text.empty())
        writeAll(tmpDir() + "/aiprotext_autosave" + std::to_string(i) + ".txt", ioTextFor(*A.docs[i].d));
}

void pollRexx() {
    if (A.rexxH < 0) return;
    char cmd[512], res[512];
    int mid = amiga_rexx_port_poll(A.rexxH, cmd, sizeof cmd);
    if (mid <= 0) return;
    int rc = 0; std::string r = execLine(cmd, rc);
    snprintf(res, sizeof res, "%s", r.c_str());
    amiga_rexx_port_reply(A.rexxH, mid, rc, res);
}

std::string firstExisting(const char* a, const char* b, const char* c = nullptr) {
    std::string s; if (readAll(a, s)) return a; if (readAll(b, s)) return b; if (c && readAll(c, s)) return c; return a;
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> rexxCmds, files; int holdMs = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--rexx") && i + 1 < argc) rexxCmds.push_back(argv[++i]);
        else if (!strcmp(argv[i], "--hold") && i + 1 < argc) holdMs = atoi(argv[++i]);
        else files.push_back(argv[i]);
    }
    setIncludeHook(includeFile);
    A.spell.loadDefault(); A.spell.loadUser(tmpDir() + "/aiprotext_user.dic");
    A.ac.loadFile(firstExisting("/sys/Apps/AiProText/support/Dictionaries/AutoCorrect.txt", "support/Dictionaries/AutoCorrect.txt"));
    A.gl.loadFile(firstExisting("/sys/Apps/AiProText/support/Dictionaries/Glossary.txt", "support/Dictionaries/Glossary.txt"));
    A.th.loadFile(firstExisting("/sys/Apps/AiWriter/support/Dictionaries/Thesaurus.dat", "../AiWriter/support/Dictionaries/Thesaurus.dat"));
    addDoc("");

    A.win = amiga_wb_win_open_at("AiProText 1.0 - ProText-style editor", 30, 28, (unsigned long)A.W, (unsigned long)A.H, AMIGA_WB_WIN_MENU);
    if (A.win < 0) { fprintf(stderr, "aiprotext: cannot open window\n"); return 1; }
    A.syn.loadBuiltins(); A.syn.loadDir("/sys/Apps/AiProText/support/Syntax"); A.syn.loadDir("support/Syntax");
    buildMenus(); attachMenus(); attachToolbar(); attachRibbon();
    amiga_wb_event_t ev;
    while (amiga_wb_win_poll_event(A.win, &ev, 0) > 0) if (ev.type == AMIGA_WB_EV_RESIZE) handleResize(ev);
    A.fb.assign((size_t)A.W * A.H, COL_BG);
    A.rexxH = amiga_rexx_port_open("PROTEXT", A.rexxPort, sizeof A.rexxPort);
    for (auto& f : files) openPath(f);
    for (auto& c : rexxCmds) { int rc; std::string r = execLine(c, rc); printf("[PROTEXT-REXX] RC=%d RES=%s\n", rc, r.c_str()); fflush(stdout); }
    setStatus(std::string("Ready. ") + (A.spell.size() ? "Dictionary " + std::to_string(A.spell.size()) + " words. " : "No dictionary. ") + "ARexx port " + (A.rexxPort[0] ? A.rexxPort : "PROTEXT.1"));
    printf("[PROTEXT-READY] WIN=%dx%d PORT=%s DICT=%zu\n", A.W, A.H, A.rexxPort[0] ? A.rexxPort : "-", A.spell.size()); fflush(stdout);
    long started = nowMs();

    while (A.running) {
        int got = amiga_wb_win_poll_event(A.win, &ev, 25);
        while (got > 0) {
            switch (ev.type) {
            case AMIGA_WB_EV_CLOSE: doCmd(C_QUIT); break;
            case AMIGA_WB_EV_RESIZE: handleResize(ev); break;
            case AMIGA_WB_EV_MENUPICK: { int c = menuToCmd(ev.code); if (c) doCmd(c); break; }
            case AMIGA_WB_EV_TOOLBAR: if (ev.code >= 100) { if (A.preview) A.preview = false; doCmd((int)ev.code); } break;
            case AMIGA_WB_EV_KEY: if (A.preview) previewKey(ev.code, false); else handleKey(ev.code, ev.qual); break;
            case AMIGA_WB_EV_RAWKEY: if (A.preview) previewKey(ev.code, true); else handleRawKey(ev.code, ev.qual); break;
            case AMIGA_WB_EV_MOUSE_DOWN: if (!A.preview) handleMouseDown(ev); break;
            case AMIGA_WB_EV_MOUSE_MOVE: if (!A.preview) handleMouseMove(ev); break;
            case AMIGA_WB_EV_MOUSE_UP: A.dragging = false; break;
            default: break;
            }
            got = amiga_wb_win_poll_event(A.win, &ev, 0);
            if (!A.running) break;
        }
        pollRexx(); autoSave();
        if (A.cntPending && nowMs() - A.cnt.at >= 350) A.dirty = true;
        if (A.dirty) {
            if (A.preview) { drawPreview(); } else renderBase();
            present(); A.dirty = false;
        }
        if (holdMs > 0 && nowMs() - started > holdMs) break;
    }
    if (A.rexxH >= 0) amiga_rexx_port_close(A.rexxH);
    amiga_wb_win_close(A.win);
    return 0;
}
