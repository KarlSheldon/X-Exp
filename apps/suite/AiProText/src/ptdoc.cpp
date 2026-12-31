// AiProText core document engine (host-testable).
#include "ptdoc.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace pt {

std::string toLower(std::string s) { for (auto &c : s) if (c >= 'A' && c <= 'Z') c += 32; else if ((unsigned char)c >= 0xC0 && (unsigned char)c <= 0xDE && (unsigned char)c != 0xD7) c += 32; return s; }
std::string toUpper(std::string s) { for (auto &c : s) if (c >= 'a' && c <= 'z') c -= 32; else if ((unsigned char)c >= 0xE0 && (unsigned char)c != 0xF7 && (unsigned char)c <= 0xFE) c -= 32; return s; }

bool Doc::isWordCh(unsigned char c) {
    if (isalnum(c) || c == '_' || c == '\'') return c < 0x80 ? true : false;
    return c >= 0xC0 && c != 0xD7 && c != 0xF7;
}

Doc::Doc() { for (int i = 0; i < 10; i++) marks[i] = -1; }

void Doc::setText(const std::string &t) {
    text = t; cur = 0; anchor = -1; undoStk.clear(); redoStk.clear();
    for (int i = 0; i < 10; i++) marks[i] = -1;
    blkB = blkE = -1; idxOk = false; dirty = false; goalCol = -1; lastTyping = false;
}

void Doc::idx() const {
    if (idxOk) return;
    ls.clear(); ls.push_back(0);
    for (size_t i = 0; i < text.size(); i++) if (text[i] == '\n') ls.push_back((int)i + 1);
    idxOk = true;
}
int Doc::lineCount() const { idx(); return (int)ls.size(); }
int Doc::lineStart(int n) const { idx(); if (n < 0) n = 0; if (n >= (int)ls.size()) n = (int)ls.size() - 1; return ls[n]; }
int Doc::lineEnd(int n) const { idx(); if (n < 0) n = 0; if (n >= (int)ls.size()) n = (int)ls.size() - 1; return n + 1 < (int)ls.size() ? ls[n + 1] - 1 : (int)text.size(); }
int Doc::lineOf(int off) const {
    idx(); if (off < 0) off = 0;
    int lo = 0, hi = (int)ls.size() - 1;
    while (lo < hi) { int m = (lo + hi + 1) / 2; if (ls[m] <= off) lo = m; else hi = m - 1; }
    return lo;
}
int Doc::colOf(int off) const {
    int l = lineOf(off), c = 0;
    for (int i = lineStart(l); i < off && i < (int)text.size(); i++) {
        if (text[i] == '\t') c += tabWidth - (c % tabWidth); else c++;
    }
    return c;
}
int Doc::offAt(int line, int col) const {
    int s = lineStart(line), e = lineEnd(line), c = 0, i = s;
    while (i < e && c < col) {
        int w = text[i] == '\t' ? tabWidth - (c % tabWidth) : 1;
        if (c + w > col) { if (col - c > w / 2) i++; break; }
        c += w; i++;
    }
    return i;
}
std::string Doc::lineText(int n) const { return text.substr(lineStart(n), lineEnd(n) - lineStart(n)); }

// ---------------- edit primitives
static void rawRep(std::string &t, int off, int len, const std::string &s) { t.replace(off, len, s); }

void Doc::replaceRange(int off, int len, const std::string &s, bool newGroup) {
    if (off < 0) off = 0;
    if (off > (int)text.size()) off = (int)text.size();
    if (off + len > (int)text.size()) len = (int)text.size() - off;
    if (len == 0 && s.empty()) return;
    Edit e; e.off = off; e.del = text.substr(off, len); e.ins = s; e.curBefore = cur;
    e.grp = (grpOpen || !newGroup) ? grpId : ++grpId;
    if (!grpOpen && !newGroup && undoStk.size()) e.grp = undoStk.back().grp;
    rawRep(text, off, len, s);
    int d = (int)s.size() - len;
    auto adj = [&](int &p) { if (p < 0) return; if (p >= off + len) p += d; else if (p > off) p = off; };
    for (int i = 0; i < 10; i++) adj(marks[i]);
    adj(blkB); adj(blkE); adj(anchor); adj(prevPos);
    if (cur > (int)text.size()) cur = (int)text.size();
    e.curAfter = cur;
    undoStk.push_back(e);
    if (undoStk.size() > 2000) undoStk.erase(undoStk.begin(), undoStk.begin() + 500);
    redoStk.clear();
    touch(); lastTyping = false;
}

bool Doc::undo() {
    if (undoStk.empty()) return false;
    int g = undoStk.back().grp;
    while (!undoStk.empty() && undoStk.back().grp == g) {
        Edit e = undoStk.back(); undoStk.pop_back();
        rawRep(text, e.off, (int)e.ins.size(), e.del);
        cur = e.curBefore; if (cur > (int)text.size()) cur = (int)text.size();
        redoStk.push_back(e);
    }
    anchor = -1; touch(); lastTyping = false; return true;
}
bool Doc::redo() {
    if (redoStk.empty()) return false;
    int g = redoStk.back().grp;
    while (!redoStk.empty() && redoStk.back().grp == g) {
        Edit e = redoStk.back(); redoStk.pop_back();
        rawRep(text, e.off, (int)e.del.size(), e.ins);
        cur = e.curAfter; if (cur > (int)text.size()) cur = (int)text.size();
        undoStk.push_back(e);
    }
    anchor = -1; touch(); lastTyping = false; return true;
}

void Doc::saveDeleted(const std::string &s) {
    if (s.empty()) return;
    deleted.push_back(s);
    if (deleted.size() > 64) deleted.erase(deleted.begin());
}
void Doc::undelete() {
    if (deleted.empty()) return;
    std::string s = deleted.back(); deleted.pop_back();
    replaceRange(cur, 0, s); cur += (int)s.size(); anchor = -1;
}

// ---------------- typing
void Doc::typeChar(unsigned char c) {
    if (hasSel()) { beginGroup(); deleteBlock(); endGroup(); }
    anchor = -1; goalCol = -1;
    if (!insertMode && cur < (int)text.size() && text[cur] != '\n') {
        replaceRange(cur, 1, std::string(1, (char)c)); cur++; return;
    }
    if (lastTyping && lastTypeEnd == cur && !undoStk.empty() && undoStk.back().del.empty() &&
        undoStk.back().off + (int)undoStk.back().ins.size() == cur) {
        Edit &e = undoStk.back();
        text.insert(cur, 1, (char)c); e.ins.push_back((char)c); cur++; e.curAfter = cur;
        for (int i = 0; i < 10; i++) if (marks[i] > cur - 1) marks[i]++;
        if (blkB > cur - 1) blkB++; if (blkE > cur - 1) blkE++;
        touch(); lastTyping = true; lastTypeEnd = cur;
    } else {
        replaceRange(cur, 0, std::string(1, (char)c)); cur++;
        undoStk.back().curAfter = cur;
        lastTyping = true; lastTypeEnd = cur;
    }
    if (wordWrap && !programMode && c != ' ' && colOf(cur) > rightMargin) {
        // word wrap: break at last space before margin
        int ls0 = lineStart(lineOf(cur)), p = cur - 1;
        while (p > ls0 && text[p] != ' ') p--;
        if (p > ls0) {
            std::string ind;
            if (autoIndent) { int q = ls0; while (q < (int)text.size() && (text[q] == ' ' || text[q] == '\t')) ind += text[q++]; }
            int saved = cur;
            beginGroup(); replaceRange(p, 1, "\n" + ind); endGroup();
            cur = saved + (int)ind.size();
            lastTyping = false;
        }
    }
}
void Doc::typeString(const std::string &s) {
    beginGroup();
    for (unsigned char c : s) { if (c == '\n') newline(); else typeChar(c); }
    endGroup();
}
void Doc::newline() {
    if (hasSel()) { beginGroup(); deleteBlock(); endGroup(); }
    anchor = -1; goalCol = -1;
    std::string ind;
    if (autoIndent || programMode) {
        int q = lineStart(lineOf(cur));
        while (q < cur && (text[q] == ' ' || text[q] == '\t')) ind += text[q++];
    }
    if (!insertMode && cur < (int)text.size()) {
        // overwrite: move to next line start
        int l = lineOf(cur);
        if (l + 1 < lineCount()) { cur = lineStart(l + 1); return; }
    }
    replaceRange(cur, 0, "\n" + ind); cur += 1 + (int)ind.size();
}
void Doc::backspace() {
    if (hasSel()) { deleteBlock(); return; }
    if (cur <= 0) return;
    anchor = -1; goalCol = -1;
    // delete one char; if in leading indent in program mode, delete to previous tab stop
    replaceRange(cur - 1, 1, ""); cur--;
}
void Doc::delChar() {
    if (hasSel()) { deleteBlock(); return; }
    if (cur >= (int)text.size()) return;
    replaceRange(cur, 1, "");
}
void Doc::delWordRight() {
    int e = cur, n = (int)text.size();
    while (e < n && isWordCh(text[e])) e++;
    while (e < n && (text[e] == ' ' || text[e] == '\t')) e++;
    if (e == cur && e < n) e++;
    saveDeleted(text.substr(cur, e - cur)); replaceRange(cur, e - cur, ""); anchor = -1;
}
void Doc::delWordLeft() {
    int s = cur;
    while (s > 0 && (text[s - 1] == ' ' || text[s - 1] == '\t')) s--;
    while (s > 0 && isWordCh(text[s - 1])) s--;
    if (s == cur && s > 0) s--;
    saveDeleted(text.substr(s, cur - s)); replaceRange(s, cur - s, ""); cur = s; anchor = -1;
}
void Doc::delToEol() {
    int e = lineEnd(lineOf(cur));
    if (e == cur && e < (int)text.size()) e++;
    saveDeleted(text.substr(cur, e - cur)); replaceRange(cur, e - cur, ""); anchor = -1;
}
void Doc::delToSol() {
    int s = lineStart(lineOf(cur));
    if (s == cur && s > 0) s--;
    saveDeleted(text.substr(s, cur - s)); replaceRange(s, cur - s, ""); cur = s; anchor = -1;
}
void Doc::delLine() {
    int l = lineOf(cur), s = lineStart(l), e = lineEnd(l);
    if (e < (int)text.size()) e++; else if (s > 0) s--;
    saveDeleted(text.substr(s, e - s)); replaceRange(s, e - s, "");
    cur = std::min(s, (int)text.size()); cur = lineStart(lineOf(cur)); anchor = -1;
}
void Doc::delToSentenceEnd() {
    int save = cur; sentenceEnd(false); int e = cur; cur = save;
    saveDeleted(text.substr(cur, e - cur)); replaceRange(cur, e - cur, ""); anchor = -1;
}
void Doc::delToSentenceStart() {
    int save = cur; sentenceStart(false); int s = cur; cur = save;
    saveDeleted(text.substr(s, cur - s)); replaceRange(s, cur - s, ""); cur = s; anchor = -1;
}
void Doc::insertLine() { int s = lineStart(lineOf(cur)); replaceRange(s, 0, "\n"); cur = s; anchor = -1; }
void Doc::transpose() {
    if (cur <= 0 || (int)text.size() < 2) return;
    int p = cur;
    if (p >= (int)text.size() || text[p] == '\n') p--;
    if (p <= 0) return;
    std::string two; two += text[p]; two += text[p - 1];
    replaceRange(p - 1, 2, two); cur = p + 1 <= (int)text.size() ? p + 1 : p;
}
void Doc::splitLine() { replaceRange(cur, 0, "\n"); }
void Doc::joinLines() {
    int e = lineEnd(lineOf(cur));
    if (e >= (int)text.size()) return;
    int n = e + 1; while (n < (int)text.size() && (text[n] == ' ' || text[n] == '\t')) n++;
    replaceRange(e, n - e, " "); cur = e;
}
void Doc::caseChar(int mode) {
    if (cur >= (int)text.size()) return;
    std::string c(1, text[cur]);
    std::string r = mode == 1 ? toUpper(c) : mode == 2 ? toLower(c) : (toUpper(c) == c ? toLower(c) : toUpper(c));
    replaceRange(cur, 1, r); cur++;
}
void Doc::caseWord(int mode) {
    int s = cur; while (s > 0 && isWordCh(text[s - 1])) s--;
    int e = cur; while (e < (int)text.size() && isWordCh(text[e])) e++;
    if (e <= s) return;
    std::string w = text.substr(s, e - s), r;
    if (mode == 1) r = toUpper(w); else if (mode == 2) r = toLower(w);
    else { r = toLower(w); r[0] = toUpper(std::string(1, r[0]))[0]; }
    replaceRange(s, e - s, r); cur = e;
}

// ---------------- movement
void Doc::moveTo(int off, bool extend, bool keepGoal) {
    if (off < 0) off = 0; if (off > (int)text.size()) off = (int)text.size();
    if (extend) { if (anchor < 0) anchor = cur; } else anchor = -1;
    if (off != cur) prevPos = cur;
    cur = off;
    if (!keepGoal) goalCol = -1;
    lastTyping = false;
}
void Doc::left(bool e) { if (!e && hasSel()) { moveTo(selB(), false); return; } moveTo(cur - 1, e); }
void Doc::right(bool e) { if (!e && hasSel()) { moveTo(selE(), false); return; } moveTo(cur + 1, e); }
void Doc::up(bool e) {
    int l = lineOf(cur); if (goalCol < 0) goalCol = colOf(cur);
    if (l == 0) { moveTo(0, e, true); return; }
    moveTo(offAt(l - 1, goalCol), e, true);
}
void Doc::down(bool e) {
    int l = lineOf(cur); if (goalCol < 0) goalCol = colOf(cur);
    if (l + 1 >= lineCount()) { moveTo((int)text.size(), e, true); return; }
    moveTo(offAt(l + 1, goalCol), e, true);
}
void Doc::wordLeft(bool e) {
    int p = cur;
    while (p > 0 && !isWordCh(text[p - 1])) p--;
    while (p > 0 && isWordCh(text[p - 1])) p--;
    moveTo(p, e);
}
void Doc::wordRight(bool e) {
    int p = cur, n = (int)text.size();
    while (p < n && isWordCh(text[p])) p++;
    while (p < n && !isWordCh(text[p])) p++;
    moveTo(p, e);
}
void Doc::home(bool e) { moveTo(lineStart(lineOf(cur)), e); }
void Doc::end(bool e) { moveTo(lineEnd(lineOf(cur)), e); }
void Doc::pageUp(int rows, bool e) {
    int l = lineOf(cur); if (goalCol < 0) goalCol = colOf(cur);
    moveTo(offAt(std::max(0, l - rows), goalCol), e, true);
}
void Doc::pageDown(int rows, bool e) {
    int l = lineOf(cur); if (goalCol < 0) goalCol = colOf(cur);
    moveTo(offAt(std::min(lineCount() - 1, l + rows), goalCol), e, true);
}
void Doc::docStart(bool e) { moveTo(0, e); }
void Doc::docEnd(bool e) { moveTo((int)text.size(), e); }
void Doc::sentenceEnd(bool e) {
    int p = cur, n = (int)text.size();
    while (p < n) {
        char c = text[p];
        if ((c == '.' || c == '!' || c == '?') && (p + 1 >= n || isspace((unsigned char)text[p + 1]))) { p++; break; }
        p++;
    }
    moveTo(p, e);
}
void Doc::sentenceStart(bool e) {
    int p = cur;
    if (p > 0) p--;
    while (p > 0 && isspace((unsigned char)text[p])) p--;
    while (p > 0) {
        char c = text[p - 1];
        if ((c == '.' || c == '!' || c == '?') && isspace((unsigned char)text[p])) break;
        p--;
    }
    while (p < (int)text.size() && isspace((unsigned char)text[p])) p++;
    moveTo(p, e);
}
void Doc::paraNext(bool e) {
    int l = lineOf(cur), n = lineCount();
    while (l < n && !lineText(l).empty()) l++;
    while (l < n && lineText(l).empty()) l++;
    moveTo(l >= n ? (int)text.size() : lineStart(l), e);
}
void Doc::paraPrev(bool e) {
    int l = lineOf(cur);
    if (l > 0 && cur == lineStart(l)) l--;
    while (l > 0 && lineText(l).empty()) l--;
    while (l > 0 && !lineText(l - 1).empty()) l--;
    moveTo(lineStart(l), e);
}
void Doc::gotoLine(int l1, bool e) { moveTo(lineStart(std::max(1, l1) - 1), e); }
void Doc::gotoColumn(int c1) { moveTo(offAt(lineOf(cur), std::max(1, c1) - 1), false); }
void Doc::setMark(int n) { if (n >= 0 && n < 10) marks[n] = cur; }
void Doc::gotoMark(int n) { if (n >= 0 && n < 10 && marks[n] >= 0) moveTo(marks[n], false); }
void Doc::gotoPrev() { moveTo(prevPos, false); }

// ---------------- blocks
void Doc::selectAll() { anchor = 0; cur = (int)text.size(); }
int Doc::wordStartAt(int off) const { int s = off; while (s > 0 && isWordCh(text[s - 1])) s--; return s; }
int Doc::wordEndAt(int off) const { int e = off; while (e < (int)text.size() && isWordCh(text[e])) e++; return e; }
std::string Doc::wordAt(int off) const { return text.substr(wordStartAt(off), wordEndAt(off) - wordStartAt(off)); }
void Doc::selectWord() { int s = wordStartAt(cur), e = wordEndAt(cur); anchor = s; cur = e; }
void Doc::selectLine() { int l = lineOf(cur); anchor = lineStart(l); cur = std::min((int)text.size(), lineEnd(l) + 1); }
void Doc::toggleBlockMarker() {
    if (blkB < 0 || (blkB >= 0 && blkE >= 0)) { blkB = cur; blkE = -1; }
    else { blkE = cur; if (blkE < blkB) std::swap(blkB, blkE); }
}
void Doc::clearBlockMarkers() { blkB = blkE = -1; anchor = -1; }
bool Doc::blockRange(int &b, int &e) const {
    if (hasSel()) { b = selB(); e = selE(); return true; }
    if (blkB >= 0 && blkE >= 0 && blkE > blkB) { b = blkB; e = blkE; return true; }
    return false;
}
std::string Doc::blockText() const {
    if (boxMode && hasSel()) return boxText();
    int b, e; if (!blockRange(b, e)) return "";
    return text.substr(b, e - b);
}
bool Doc::deleteBlock() {
    if (boxMode && hasSel()) { boxDelete(); return true; }
    int b, e; if (!blockRange(b, e)) return false;
    saveDeleted(text.substr(b, e - b));
    replaceRange(b, e - b, ""); cur = b; anchor = -1; blkB = blkE = -1; return true;
}
void Doc::pasteText(const std::string &s) {
    if (s.empty()) return;
    beginGroup();
    if (hasSel()) deleteBlock();
    replaceRange(cur, 0, s); cur += (int)s.size(); anchor = -1;
    endGroup();
}
void Doc::copyBlockHere() {
    std::string t = blockText(); if (t.empty()) return;
    int b, e; if (blockRange(b, e) && cur > b && cur < e) return;
    pasteText(t);
}
void Doc::moveBlockHere() {
    int b, e; if (!blockRange(b, e)) return;
    if (cur > b && cur < e) return;
    std::string t = text.substr(b, e - b);
    beginGroup();
    int at = cur;
    if (at >= e) { replaceRange(b, e - b, ""); at -= (e - b); replaceRange(at, 0, t); }
    else { replaceRange(at, 0, t); replaceRange(b + (int)t.size(), e - b, ""); }
    cur = at + (int)t.size(); anchor = -1; blkB = blkE = -1;
    endGroup();
}
std::string Doc::boxText() const {
    int la = lineOf(anchor), lb = lineOf(cur), ca = colOf(anchor), cb = colOf(cur);
    int l0 = std::min(la, lb), l1 = std::max(la, lb), c0 = std::min(ca, cb), c1 = std::max(ca, cb);
    std::string r;
    for (int l = l0; l <= l1; l++) {
        int a = offAt(l, c0), b = offAt(l, c1);
        if (b > a) r += text.substr(a, b - a);
        if (l < l1) r += '\n';
    }
    return r;
}
void Doc::boxDelete() {
    int la = lineOf(anchor), lb = lineOf(cur), ca = colOf(anchor), cb = colOf(cur);
    int l0 = std::min(la, lb), l1 = std::max(la, lb), c0 = std::min(ca, cb), c1 = std::max(ca, cb);
    saveDeleted(boxText());
    beginGroup();
    for (int l = l1; l >= l0; l--) { int a = offAt(l, c0), b = offAt(l, c1); if (b > a) replaceRange(a, b - a, ""); }
    endGroup();
    cur = offAt(l0, c0); anchor = -1;
}

// ---------------- search
bool Doc::wordBoundary(int a, int b) const {
    bool L = a > 0 && isWordCh(text[a - 1]) && a < (int)text.size() && isWordCh(text[a]);
    bool R = b < (int)text.size() && b > 0 && isWordCh(text[b]) && isWordCh(text[b - 1]);
    return !L && !R;
}
namespace {
struct M {
    const std::string &t; const std::string &p; const FindOpts &o;
    int ci(unsigned char c) const { return o.matchCase ? c : (c >= 'A' && c <= 'Z' ? c + 32 : c); }
    bool run(size_t pi, size_t ti, size_t &end) const {
        while (pi < p.size()) {
            unsigned char pc = p[pi];
            if (o.wildcards && pc == '?') { if (ti >= t.size() || t[ti] == '\n') return false; pi++; ti++; continue; }
            if (o.wildcards && pc == '*') {
                size_t k = ti;
                while (true) { size_t e2; if (run(pi + 1, k, e2)) { end = e2; return true; } if (k >= t.size() || t[k] == '\n') return false; k++; }
            }
            if (o.ignoreSpace && (pc == ' ' || pc == '\t')) {
                while (pi < p.size() && (p[pi] == ' ' || p[pi] == '\t')) pi++;
                size_t k = ti; while (k < t.size() && (t[k] == ' ' || t[k] == '\t')) k++;
                if (k == ti) return false; ti = k; continue;
            }
            if (ti >= t.size() || ci((unsigned char)t[ti]) != ci(pc)) return false;
            pi++; ti++;
        }
        end = ti; return true;
    }
};
}
bool Doc::matchAt(const std::string &t, int pos, const std::string &pat, const FindOpts &o, int &mlen) const {
    M m{t, pat, o}; size_t e;
    if (!m.run(0, (size_t)pos, e)) return false;
    mlen = (int)e - pos;
    if (o.wholeWord && !wordBoundary(pos, pos + mlen)) return false;
    return true;
}
int Doc::findFrom(const std::string &pat, const FindOpts &o, int from, int &mlen) const {
    if (pat.empty()) return -1;
    int n = (int)text.size();
    if (!o.backwards) { for (int p = std::max(0, from); p <= n; p++) if (matchAt(text, p, pat, o, mlen) && mlen > 0) return p; }
    else { for (int p = std::min(from, n); p >= 0; p--) if (matchAt(text, p, pat, o, mlen) && mlen > 0) return p; }
    return -1;
}
bool Doc::find(const std::string &pat, const FindOpts &o, bool fromCursor) {
    int mlen = 0, from;
    if (!o.backwards) from = fromCursor ? (hasSel() ? selE() : cur) : 0;
    else from = fromCursor ? (hasSel() ? selB() - 1 : cur - 1) : (int)text.size();
    int p = findFrom(pat, o, from, mlen);
    if (p < 0 && fromCursor) p = findFrom(pat, o, o.backwards ? (int)text.size() : 0, mlen);   // wrap
    if (p < 0) return false;
    prevPos = cur; anchor = p; cur = p + mlen; goalCol = -1; return true;
}
bool Doc::replaceCurrent(const std::string &rep) {
    if (!hasSel()) return false;
    int b = selB(), e = selE();
    replaceRange(b, e - b, rep); cur = b + (int)rep.size(); anchor = -1; return true;
}
int Doc::replaceAll(const std::string &pat, const std::string &rep, const FindOpts &o0, bool selOnly) {
    FindOpts o = o0; o.backwards = false;
    int lo = 0, hi = (int)text.size();
    if (selOnly) { int b, e; if (!blockRange(b, e)) return 0; lo = b; hi = e; }
    std::string out; int count = 0, p = lo, mlen = 0;
    std::string head = text.substr(0, lo), tail = text.substr(hi), mid = text.substr(lo, hi - lo);
    Doc tmp; tmp.text = mid; // search inside region only
    int pos = 0;
    while (pos <= (int)mid.size()) {
        int f = tmp.findFrom(pat, o, pos, mlen);
        if (f < 0) break;
        out += mid.substr(pos, f - pos); out += rep; pos = f + mlen; count++;
    }
    (void)p;
    if (!count) return 0;
    out += mid.substr(pos);
    replaceRange(lo, hi - lo, out);
    cur = std::min(cur, (int)text.size()); anchor = -1;
    return count;
}

// ---------------- formatting
static std::string flow(const std::string &para, int width, bool just, const std::string &indent) {
    std::vector<std::string> words; std::string w;
    for (char c : para) { if (isspace((unsigned char)c)) { if (!w.empty()) words.push_back(w), w.clear(); } else w += c; }
    if (!w.empty()) words.push_back(w);
    std::string out; std::vector<std::string> line; int len = 0;
    auto flush = [&](bool last) {
        if (line.empty()) return;
        std::string l = indent; int target = width - (int)indent.size();
        if (just && !last && line.size() > 1) {
            int chars = 0; for (auto &x : line) chars += (int)x.size();
            int gaps = (int)line.size() - 1, spaces = std::max(gaps, target - chars);
            for (size_t i = 0; i < line.size(); i++) {
                l += line[i];
                if ((int)i < gaps) { int s = spaces / gaps + ((int)i < spaces % gaps ? 1 : 0); l.append(s, ' '); }
            }
        } else for (size_t i = 0; i < line.size(); i++) { if (i) l += ' '; l += line[i]; }
        out += l; if (!last) out += '\n';
        line.clear(); len = 0;
    };
    for (auto &x : words) {
        int add = (int)x.size() + (line.empty() ? 0 : 1);
        if (!line.empty() && (int)indent.size() + len + add > width) flush(false);
        add = (int)x.size() + (line.empty() ? 0 : 1);
        line.push_back(x); len += add;
    }
    flush(true);
    return out;
}
static bool isCmdLine(const std::string &l) { return !l.empty() && (l[0] == '>' || l[0] == '<'); }
void Doc::formatParagraph() {
    int l = lineOf(cur), n = lineCount();
    if (lineText(l).empty() || isCmdLine(lineText(l))) return;
    int a = l, b = l;
    while (a > 0 && !lineText(a - 1).empty() && !isCmdLine(lineText(a - 1))) a--;
    while (b + 1 < n && !lineText(b + 1).empty() && !isCmdLine(lineText(b + 1))) b++;
    int s = lineStart(a), e = lineEnd(b);
    std::string first = lineText(a), ind;
    for (char c : first) { if (c == ' ') ind += c; else break; }
    std::string r = flow(text.substr(s, e - s), rightMargin, justify, ind);
    beginGroup(); replaceRange(s, e - s, r); endGroup();
    cur = s + (int)r.size(); anchor = -1;
}
void Doc::justifyParagraph() { bool j = justify; justify = true; formatParagraph(); justify = j; }
void Doc::formatAll() {
    std::string out; int n = lineCount(), i = 0;
    while (i < n) {
        std::string l = lineText(i);
        if (l.empty() || isCmdLine(l)) { out += l; if (i + 1 < n) out += '\n'; i++; continue; }
        int j = i; std::string blk;
        while (j < n && !lineText(j).empty() && !isCmdLine(lineText(j))) { blk += lineText(j); blk += '\n'; j++; }
        std::string ind; for (char c : l) { if (c == ' ') ind += c; else break; }
        out += flow(blk, rightMargin, justify, ind); if (j < n) out += '\n';
        i = j;
    }
    int save = cur; beginGroup(); replaceRange(0, (int)text.size(), out); endGroup(); cur = std::min(save, (int)text.size()); anchor = -1;
}
void Doc::alignLine(int how) {
    int l = lineOf(cur), s = lineStart(l), e = lineEnd(l);
    std::string t = text.substr(s, e - s);
    size_t a = t.find_first_not_of(" \t"); if (a == std::string::npos) return;
    size_t z = t.find_last_not_of(" \t"); t = t.substr(a, z - a + 1);
    int pad = how == 1 ? (rightMargin - (int)t.size()) / 2 : how == 2 ? rightMargin - (int)t.size() : 0;
    if (pad < 0) pad = 0;
    replaceRange(s, e - s, std::string(pad, ' ') + t); cur = lineEnd(l);
}
void Doc::centreLine() { alignLine(1); }
void Doc::indentBlock(int delta) {
    int b, e; if (!blockRange(b, e)) { b = e = cur; }
    int l0 = lineOf(b), l1 = lineOf(e > b ? e - 1 : e);
    beginGroup();
    for (int l = l1; l >= l0; l--) {
        int s = lineStart(l);
        if (delta > 0) replaceRange(s, 0, std::string(delta, ' '));
        else { int k = 0; while (k < -delta && s + k < (int)text.size() && text[s + k] == ' ') k++; if (k) replaceRange(s, k, ""); }
    }
    endGroup();
}

// ---------------- tools
Stats Doc::stats(bool blockOnly) const {
    Stats st; std::string t = text; int b, e;
    if (blockOnly && blockRange(b, e)) t = text.substr(b, e - b);
    st.chars = (int)t.size();
    std::map<std::string, int> freq; std::string w; bool prevBlank = true;
    for (size_t i = 0; i <= t.size(); i++) {
        unsigned char c = i < t.size() ? t[i] : ' ';
        if (isWordCh(c) || (c == '-' && !w.empty())) w += (char)c;
        else if (!w.empty()) { while (!w.empty() && (w.back() == '\'' || w.back() == '-')) w.pop_back(); if (!w.empty()) { st.words++; freq[toLower(w)]++; } w.clear(); }
        if ((c == '.' || c == '!' || c == '?') && (i + 1 >= t.size() || isspace((unsigned char)t[i + 1]))) st.sentences++;
    }
    int ln = 1; for (char c : t) if (c == '\n') ln++;
    st.lines = ln;
    size_t pos = 0; prevBlank = true;
    while (pos <= t.size()) {
        size_t nl = t.find('\n', pos); if (nl == std::string::npos) nl = t.size();
        bool blank = t.find_first_not_of(" \t", pos) >= nl;
        if (!blank && prevBlank) st.paragraphs++;
        prevBlank = blank; pos = nl + 1;
    }
    std::vector<std::pair<std::string, int>> v(freq.begin(), freq.end());
    std::stable_sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.second > b.second; });
    for (size_t i = 0; i < v.size() && i < 10; i++) st.top.push_back(v[i]);
    return st;
}
void Doc::sortLines(bool desc, bool icase) {
    int b, e, l0, l1;
    if (blockRange(b, e)) { l0 = lineOf(b); l1 = lineOf(e > b ? e - 1 : e); } else { l0 = 0; l1 = lineCount() - 1; }
    std::vector<std::string> v; for (int l = l0; l <= l1; l++) v.push_back(lineText(l));
    std::stable_sort(v.begin(), v.end(), [&](const std::string &a, const std::string &b2) {
        return icase ? toLower(a) < toLower(b2) : a < b2; });
    if (desc) std::reverse(v.begin(), v.end());
    std::string r; for (size_t i = 0; i < v.size(); i++) { r += v[i]; if (i + 1 < v.size()) r += '\n'; }
    int s = lineStart(l0), en = lineEnd(l1);
    beginGroup(); replaceRange(s, en - s, r); endGroup(); cur = s; anchor = -1;
}
void Doc::numberLines(bool add) {
    int b, e, l0, l1;
    if (blockRange(b, e)) { l0 = lineOf(b); l1 = lineOf(e > b ? e - 1 : e); } else { l0 = 0; l1 = lineCount() - 1; }
    beginGroup();
    for (int l = l1; l >= l0; l--) {
        int s = lineStart(l);
        if (add) { char buf[16]; snprintf(buf, sizeof buf, "%4d  ", l - l0 + 1); replaceRange(s, 0, buf); }
        else { int k = 0; while (s + k < (int)text.size() && text[s + k] == ' ') k++; int d = k; while (s + d < (int)text.size() && isdigit((unsigned char)text[s + d])) d++;
               if (d > k) { while (s + d < (int)text.size() && text[s + d] == ' ' && d - k < 8) d++; replaceRange(s, d, ""); } }
    }
    endGroup();
}
void Doc::caseBlock(int mode) {
    int b, e; if (!blockRange(b, e)) { b = wordStartAt(cur); e = wordEndAt(cur); }
    if (e <= b) return;
    std::string t = text.substr(b, e - b), r;
    if (mode == 1) r = toUpper(t); else if (mode == 2) r = toLower(t);
    else if (mode == 3) { r = toLower(t); bool st = true; for (auto &c : r) { if (isWordCh(c)) { if (st) c = toUpper(std::string(1, c))[0]; st = false; } else st = true; } }
    else { r = t; for (auto &c : r) { std::string x(1, c); std::string u = toUpper(x); c = (u == x) ? toLower(x)[0] : u[0]; } }
    replaceRange(b, e - b, r); cur = e; anchor = -1;
}
static void sumTokens(const std::string &s, double &sum, bool &found) {
    size_t i = 0;
    while (i < s.size()) {
        if (isdigit((unsigned char)s[i]) || ((s[i] == '-' || s[i] == '+') && i + 1 < s.size() && isdigit((unsigned char)s[i + 1]))) {
            std::string tok; tok += s[i++];
            while (i < s.size() && (isdigit((unsigned char)s[i]) || s[i] == ',' || s[i] == '.')) { if (s[i] != ',') tok += s[i]; i++; }
            sum += atof(tok.c_str()); found = true;
        } else i++;
    }
}
double Doc::addColumn(bool &found) const {
    double sum = 0; found = false;
    if (boxMode && hasSel()) { sumTokens(boxText(), sum, found); return sum; }
    int b, e; if (blockRange(b, e)) { sumTokens(text.substr(b, e - b), sum, found); return sum; }
    // column under cursor: contiguous numeric lines above and below
    int l = lineOf(cur), col = colOf(cur);
    auto numAt = [&](int ln, double &v) -> bool {
        std::string t = lineText(ln); int off = offAt(ln, col) - lineStart(ln);
        int s = off; while (s > 0 && (isdigit((unsigned char)t[s - 1]) || t[s - 1] == '.' || t[s - 1] == ',' || t[s - 1] == '-')) s--;
        int en = off; while (en < (int)t.size() && (isdigit((unsigned char)t[en]) || t[en] == '.' || t[en] == ',')) en++;
        if (en <= s) return false;
        double sm = 0; bool f = false; sumTokens(t.substr(s, en - s), sm, f); v = sm; return f; };
    double v;
    for (int ln = l; ln >= 0 && numAt(ln, v); ln--) { sum += v; found = true; }
    for (int ln = l + 1; ln < lineCount() && numAt(ln, v); ln++) { sum += v; found = true; }
    return sum;
}
void Doc::stripTrailing() {
    std::string out; int n = lineCount();
    for (int l = 0; l < n; l++) { std::string t = lineText(l); while (!t.empty() && (t.back() == ' ' || t.back() == '\t')) t.pop_back(); out += t; if (l + 1 < n) out += '\n'; }
    if (out == text) return;
    int sv = cur; beginGroup(); replaceRange(0, (int)text.size(), out); endGroup(); cur = std::min(sv, (int)text.size());
}
void Doc::expandTabs() {
    std::string out; int col = 0;
    for (char c : text) { if (c == '\t') { int w = tabWidth - col % tabWidth; out.append(w, ' '); col += w; } else { out += c; col = c == '\n' ? 0 : col + 1; } }
    if (out == text) return;
    int sv = cur; beginGroup(); replaceRange(0, (int)text.size(), out); endGroup(); cur = std::min(sv, (int)text.size());
}
std::string Doc::pageMarkers() const { return ""; }

} // namespace pt
