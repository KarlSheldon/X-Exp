#include "ptprint.hpp"
#include "ptconv.hpp"
#include "ptfont.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace pt {

static FileInclude g_include = nullptr;
void setIncludeHook(FileInclude fn) { g_include = fn; }

static std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r"); if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r"); return s.substr(a, b - a + 1);
}
static std::vector<std::string> splitLines(const std::string &t) {
    std::vector<std::string> v; size_t p = 0;
    while (p <= t.size()) { size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size(); v.push_back(t.substr(p, e - p)); p = e + 1; }
    if (!v.empty() && v.back().empty() && !t.empty() && t.back() == '\n') v.pop_back();
    return v;
}
static std::string up(std::string s) { for (auto &c : s) c = (char)toupper((unsigned char)c); return s; }

void applyPaper(PrintSettings &ps, int p) {
    ps.paperPreset = p;
    switch (p) { case 1: ps.pageW = 8.5; ps.pageH = 11; break; case 2: ps.pageW = 8.5; ps.pageH = 14; break;
                 case 3: ps.pageW = 5.83; ps.pageH = 8.27; break; default: ps.pageW = 8.27; ps.pageH = 11.69; }
}
double parseSize(const std::string &str, double defUnit) {
    std::string s = trim(str); if (s.empty()) return 0;
    char *end; double v = strtod(s.c_str(), &end); std::string u = trim(end);
    if (u == "\"" || u == "in") return v;
    if (u == "mm") return v / 25.4;
    if (u == "cm") return v / 2.54;
    return v * defUnit;
}
std::string toRoman(int n, bool lower) {
    static const int v[] = {1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1};
    static const char *s[] = {"M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I"};
    std::string r; if (n <= 0) return "0";
    for (int i = 0; i < 13; i++) while (n >= v[i]) { r += s[i]; n -= v[i]; }
    if (lower) for (auto &c : r) c = (char)tolower(c);
    return r;
}
std::string pageNumberText(int n, bool roman) { return roman ? toRoman(n, true) : std::to_string(n); }

// ---------------------------------------------------------------- mail merge programme
namespace {
struct Val { bool str = false; std::string s; double n = 0; };
struct Ev {
    std::map<std::string, std::string> &vars; const std::string &e; size_t p = 0; int dp = -1;
    Ev(std::map<std::string, std::string> &v, const std::string &ex) : vars(v), e(ex) {}
    void ws() { while (p < e.size() && isspace((unsigned char)e[p])) p++; }
    static std::string fmt(double n, int dp) {
        char b[64];
        if (dp >= 0) snprintf(b, sizeof b, "%.*f", dp, n);
        else if (n == floor(n) && fabs(n) < 1e12) snprintf(b, sizeof b, "%.0f", n);
        else { snprintf(b, sizeof b, "%.6f", n); std::string r = b; while (!r.empty() && r.back() == '0') r.pop_back(); if (!r.empty() && r.back() == '.') r.pop_back(); return r; }
        return b;
    }
    static bool isNum(const std::string &s) { if (s.empty()) return false; char *en; strtod(s.c_str(), &en); return *en == 0; }
    Val mk(double n) { Val v; v.n = n; v.s = fmt(n, dp); return v; }
    Val mkS(const std::string &s) { Val v; v.str = true; v.s = s; return v; }
    double num(const Val &v) { return v.str ? atof(v.s.c_str()) : v.n; }
    Val primary() {
        ws(); if (p >= e.size()) return mkS("");
        char c = e[p];
        if (c == '"') { size_t q = e.find('"', p + 1); if (q == std::string::npos) q = e.size(); std::string s = e.substr(p + 1, q - p - 1); p = q + 1; return mkS(s); }
        if (c == '(') { p++; Val v = orx(); ws(); if (p < e.size() && e[p] == ')') p++; return v; }
        if (isdigit((unsigned char)c) || c == '.' || (c == '-' && p + 1 < e.size() && (isdigit((unsigned char)e[p + 1]) || e[p + 1] == '('))) {
            if (c == '-' && e[p + 1] == '(') { p++; Val v = primary(); return mk(-num(v)); }
            char *en; double n = strtod(e.c_str() + p, &en); p = en - e.c_str(); return mk(n);
        }
        std::string id; while (p < e.size() && (isalnum((unsigned char)e[p]) || e[p] == '.' || e[p] == '_' || e[p] == '?' || (unsigned char)e[p] >= 0xC0)) id += e[p++];
        std::string U = up(id);
        if (U == "NOT") { Val v = primary(); return mk(num(v) == 0 && v.s.empty() ? 1 : (num(v) == 0 ? 1 : 0)); }
        ws();
        if (p < e.size() && e[p] == '(' && (U == "ABS" || U == "INT" || U == "FRAC" || U == "LEN" || U == "LWR" || U == "UPR" || U == "ROUND" || U == "ISNUM" || U == "EXISTS")) {
            p++; Val a = orx(); ws(); if (p < e.size() && e[p] == ')') p++;
            if (U == "ABS") return mk(fabs(num(a))); if (U == "INT") return mk(trunc(num(a)));
            if (U == "FRAC") return mk(num(a) - trunc(num(a))); if (U == "ROUND") return mk(floor(num(a) + 0.5));
            if (U == "LEN") return mk((double)a.s.size()); if (U == "ISNUM") return mk(isNum(a.s) ? 1 : 0);
            if (U == "EXISTS") { FILE *f = fopen(a.s.c_str(), "rb"); if (f) fclose(f); return mk(f ? 1 : 0); }
            std::string r = a.s; for (auto &ch : r) ch = (char)(U == "LWR" ? tolower((unsigned char)ch) : toupper((unsigned char)ch)); return mkS(r);
        }
        auto it = vars.find(id);
        if (it == vars.end()) return mkS("");
        if (isNum(it->second)) { Val v; v.n = atof(it->second.c_str()); v.s = it->second; return v; }
        return mkS(it->second);
    }
    Val mul() { Val l = primary(); for (;;) { ws(); if (p < e.size() && (e[p] == '*' || e[p] == '/')) { char o = e[p++]; Val r = primary(); double b = num(r); l = mk(o == '*' ? num(l) * b : (b != 0 ? num(l) / b : 0)); } else break; } return l; }
    Val add() {
        Val l = mul();
        for (;;) { ws(); if (p < e.size() && (e[p] == '+' || e[p] == '-')) { char o = e[p++]; Val r = mul();
            if (o == '+' && (l.str || r.str)) l = mkS(l.s + r.s); else l = mk(o == '+' ? num(l) + num(r) : num(l) - num(r)); } else break; }
        return l;
    }
    Val cmp() {
        Val l = add(); ws();
        std::string op; while (p < e.size() && (e[p] == '<' || e[p] == '>' || e[p] == '=')) op += e[p++];
        if (op.empty()) {
            size_t sv = p; std::string w; while (p < e.size() && isalpha((unsigned char)e[p])) w += (char)toupper((unsigned char)e[p++]);
            if (w == "IN" || w == "NOTIN") { Val r = add(); bool in = r.s.find(l.s) != std::string::npos; return mk((w == "IN") == in ? 1 : 0); }
            p = sv; return l;
        }
        Val r = add(); int c;
        if (l.str || r.str) c = l.s.compare(r.s); else c = num(l) < num(r) ? -1 : num(l) > num(r) ? 1 : 0;
        bool t = op == "=" ? c == 0 : op == "<>" ? c != 0 : op == "<" ? c < 0 : op == ">" ? c > 0 : op == "<=" ? c <= 0 : op == ">=" ? c >= 0 : false;
        return mk(t ? 1 : 0);
    }
    Val andx() { Val l = cmp(); for (;;) { ws(); size_t sv = p; std::string w; while (p < e.size() && isalpha((unsigned char)e[p])) w += (char)toupper((unsigned char)e[p++]); if (w == "AND") { Val r = cmp(); l = mk(num(l) != 0 && num(r) != 0); } else { p = sv; break; } } return l; }
    Val orx() { Val l = andx(); for (;;) { ws(); size_t sv = p; std::string w; while (p < e.size() && isalpha((unsigned char)e[p])) w += (char)toupper((unsigned char)e[p++]); if (w == "OR") { Val r = andx(); l = mk(num(l) != 0 || num(r) != 0); } else { p = sv; break; } } return l; }
};
std::string subst(const std::string &l, std::map<std::string, std::string> &vars) {
    std::string out;
    for (size_t i = 0; i < l.size(); i++) {
        if (l[i] == '&') {
            size_t e = l.find('&', i + 1);
            if (e != std::string::npos && e > i + 1) {
                std::string nm = l.substr(i + 1, e - i - 1); bool ok = true;
                for (char c : nm) if (!(isalnum((unsigned char)c) || c == '.' || c == '_' || c == '?' || (unsigned char)c >= 0xC0)) ok = false;
                if (ok && vars.count(nm)) { out += vars[nm]; i = e; continue; }
            }
        }
        out += l[i];
    }
    return out;
}
}

std::string mergeExpand(const std::string &text, std::vector<std::string> *msgs) {
    std::vector<std::string> lines = splitLines(text);
    bool uses = false;
    for (auto &l : lines) if (l.size() >= 3 && l[0] == '>' && (up(l.substr(1, 2)) == "DF" || up(l.substr(1, 2)) == "SV" || up(l.substr(1, 2)) == "RU" || up(l.substr(1, 2)) == "IF")) { uses = true; break; }
    if (!uses) return text;
    std::map<std::string, std::string> vars;
    std::vector<std::string> dfiles, data; size_t dpos = 0, dfi = 0; bool haveData = false;
    std::string result; int dp = -1;
    auto loadNext = [&]() {
        data.clear(); dpos = 0;
        while (dfi < dfiles.size()) {
            FILE *f = fopen(dfiles[dfi++].c_str(), "rb");
            if (!f) { if (msgs) msgs->push_back("Cannot open data file"); continue; }
            std::string c; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) c.append(b, n); fclose(f);
            data = splitLines(normalizeEol(c)); return;
        }
    };
    auto exhausted = [&]() { for (;;) { if (dpos < data.size()) { size_t q = dpos; while (q < data.size() && trim(data[q]).empty()) q++; if (q < data.size()) return false; } if (dfi >= dfiles.size()) return true; loadNext(); } };
    int guard = 0; bool first = true;
    for (;;) {
        if (++guard > 5000) break;
        std::string pass; bool tookData = false, pastEnd = false, skipRest = false;
        struct IfS { bool parent, cond, taken; }; std::vector<IfS> ifs; std::vector<size_t> loops;
        bool act = true;
        for (size_t ip = 0; ip < lines.size() && !skipRest; ip++) {
            const std::string &l = lines[ip];
            bool cmd = l.size() >= 3 && l[0] == '>' && isalpha((unsigned char)l[1]) && isalpha((unsigned char)l[2]);
            if (!cmd) { if (act) { pass += subst(l, vars); pass += '\n'; } continue; }
            std::string c = up(l.substr(1, 2)), arg = l.size() > 3 ? trim(l.substr(3)) : "";
            if (c == "IF" || c == "ID" || c == "IU" || c == "IE") {
                bool v = false;
                if (c == "IF") { Ev ev(vars, arg); ev.dp = dp; Val r = ev.orx(); v = ev.num(r) != 0; }
                else if (c == "ID") v = vars.count(arg) > 0; else if (c == "IU") v = !vars.count(arg);
                else v = haveData ? exhausted() : true;
                ifs.push_back({act, v, v}); act = act && v; continue;
            }
            if (c == "EL") { if (!ifs.empty()) { act = ifs.back().parent && !ifs.back().cond; } continue; }
            if (c == "EI") { if (!ifs.empty()) { act = ifs.back().parent; ifs.pop_back(); } continue; }
            if (!act) {
                if (c == "RP") loops.push_back(ip);   // keep nesting balanced
                continue;
            }
            if (c == "SV") {
                size_t eq = arg.find('='); if (eq == std::string::npos) continue;
                std::string nm = trim(arg.substr(0, eq)); Ev ev(vars, arg.substr(eq + 1)); ev.dp = dp; Val r = ev.orx(); vars[nm] = r.str ? r.s : Ev::fmt(r.n, dp);
            } else if (c == "DF") {
                dfiles.clear(); dfi = 0; data.clear(); dpos = 0; haveData = true;
                size_t p = 0; while (p < arg.size()) { size_t q = arg.find(' ', p); if (q == std::string::npos) q = arg.size(); if (q > p) dfiles.push_back(arg.substr(p, q - p)); p = q + 1; }
                if (first) loadNext();
                else { data.clear(); }
            } else if (c == "CF") { haveData = false; }
            else if (c == "RU" || c == "RV" || c == "RL") {
                size_t p = 0; bool firstVar = true;
                while (p < arg.size()) {
                    size_t q = arg.find_first_of(" ,", p); if (q == std::string::npos) q = arg.size();
                    std::string nm = arg.substr(p, q - p); p = q + 1; if (nm.empty()) continue;
                    if (firstVar) { while (dpos < data.size() && trim(data[dpos]).empty()) dpos++; if (dpos >= data.size() && dfi < dfiles.size()) { loadNext(); while (dpos < data.size() && trim(data[dpos]).empty()) dpos++; } firstVar = false; }
                    if (dpos < data.size()) { vars[nm] = data[dpos++]; tookData = true; } else { vars[nm] = ""; pastEnd = true; }
                }
            } else if (c == "AV") {
                size_t p = 0; while (p < arg.size()) { size_t q = arg.find_first_of(" ,", p); if (q == std::string::npos) q = arg.size(); std::string nm = arg.substr(p, q - p); p = q + 1; if (!nm.empty() && nm[0] != '"' && !isdigit((unsigned char)nm[0]) && !vars.count(nm)) vars[nm] = ""; }
            } else if (c == "DP") { dp = (up(arg) == "R") ? -1 : atoi(arg.c_str()); }
            else if (c == "RP") loops.push_back(ip);
            else if (c == "UN") {
                Ev ev(vars, arg); ev.dp = dp; Val r = ev.orx();
                if (!loops.empty()) { if (ev.num(r) == 0 && ++guard < 5000) ip = loops.back(); else loops.pop_back(); }
            } else if (c == "SK") { Ev ev(vars, arg); Val r = ev.orx(); if (ev.num(r) != 0) skipRest = true; }
            else if (c == "DM" || c == "ST" || c == "WT" || c == "CS") { if (msgs) msgs->push_back(subst(arg, vars)); }
            else { pass += l; pass += '\n'; }   // pass layout commands through
        }
        first = false;
        if (haveData && (pastEnd && !tookData)) break;           // data exhausted before this pass
        result += pass;
        if (!haveData || exhausted()) break;
        result += ">PA\n";
    }
    return result;
}

// ---------------------------------------------------------------- layout
static int visLen(const std::string &s) { int n = 0; for (char c : s) if (c != STY_BOLD && c != STY_ITALIC && c != STY_UNDER) n++; return n; }
static std::string expandTabs(const std::string &s) {
    std::string r; int col = 0;
    for (char c : s) { if (c == '\t') { int w = 8 - col % 8; r.append(w, ' '); col += w; } else { r += c; if (c != STY_BOLD && c != STY_ITALIC && c != STY_UNDER) col++; } }
    return r;
}
static std::vector<std::string> wrapLine(const std::string &s, int width) {
    std::vector<std::string> out;
    if (visLen(s) <= width) { out.push_back(s); return out; }
    std::string rest = s;
    while (visLen(rest) > width) {
        int cnt = 0; size_t cut = std::string::npos, i = 0;
        for (; i < rest.size(); i++) {
            char c = rest[i]; if (c == STY_BOLD || c == STY_ITALIC || c == STY_UNDER) continue;
            if (cnt >= width) break;
            if (c == ' ') cut = i; cnt++;
        }
        if (cut == std::string::npos || cut == 0) cut = i;
        out.push_back(rest.substr(0, cut));
        size_t nx = cut; while (nx < rest.size() && rest[nx] == ' ') nx++;
        rest = rest.substr(nx);
    }
    if (!rest.empty()) out.push_back(rest);
    return out;
}
static std::string justifyTo(const std::string &s, int width) {
    int vl = visLen(s); if (vl >= width) return s;
    size_t ind = 0; while (ind < s.size() && s[ind] == ' ') ind++;
    std::vector<size_t> gaps; for (size_t i = ind; i < s.size(); i++) if (s[i] == ' ' && i + 1 < s.size() && s[i + 1] != ' ' && s[i - 1] != ' ') gaps.push_back(i);
    if (gaps.empty()) return s;
    int extra = width - vl; std::string r; size_t g = 0;
    for (size_t i = 0; i < s.size(); i++) {
        r += s[i];
        if (g < gaps.size() && i == gaps[g]) { int add = extra / (int)gaps.size() + ((int)g < extra % (int)gaps.size() ? 1 : 0); r.append(add, ' '); g++; }
    }
    return r;
}

namespace {
struct Builder {
    Layout L; PrintSettings e; Page cur; double used = 0; bool content = false;
    int pageNo = 1; int notesN = 0; double notesH = 0; int ruler = 0; int incDepth = 0;
    void geom() {
        double lw = e.pageW, lh = e.pageH; if (e.landscape && lw < lh) std::swap(lw, lh); if (!e.landscape && lw > lh && false) std::swap(lw, lh);
        L.eff = e; L.eff.pageW = lw; L.eff.pageH = lh;
        double sm = e.sm; L.charW = e.fontPt * 0.6; L.lineH = e.fontPt * 1.2 * e.lineSpacing;
        L.cpl = (int)floor((lw - 2 * sm) * 72.0 / L.charW + 0.001); if (L.cpl < 10) L.cpl = 10;
        L.rows = (int)floor((lh - e.tm - e.bm) * 72.0 / L.lineH);
    }
    double lmFor(int n) { double s = e.sm; return (n % 2 == 0) ? (e.em >= 0 ? e.em : s) : (e.om >= 0 ? e.om : s); }
    double textH() { double lh = L.eff.pageH; return (lh - e.tm - e.bm) * 72.0 - notesH; }
    void begin() { cur = Page(); cur.number = pageNo; cur.lm = lmFor(pageNo); used = 0; content = false; notesH = 0; }
    void endPage(bool force) {
        if (!content && !force) return;
        std::string h = (pageNo % 2 == 0) ? (e.evenHeader.empty() ? e.header : e.evenHeader) : (e.oddHeader.empty() ? e.header : e.oddHeader);
        std::string f = (pageNo % 2 == 0) ? (e.evenFooter.empty() ? e.footer : e.evenFooter) : (e.oddFooter.empty() ? e.footer : e.oddFooter);
        auto sub = [&](std::string s) { std::string r; for (char c : s) { if (c == '%') r += pageNumberText(pageNo, e.roman); else r += c; } return r; };
        cur.header = sub(h); cur.footer = sub(f);
        L.pages.push_back(cur); pageNo++; begin();
    }
    void addLine(const std::string &s, double factor = 1.0) {
        double lh = L.lineH * factor;
        if (e.blankSuppress && s.empty() && !content) return;
        if (used + lh > textH() + 0.01 && content) {
            // orphan control: do not leave a single paragraph-opening line at the foot
            std::string carry; bool mv = false;
            if (e.widowOrphan && cur.lines.size() >= 2 && !s.empty() && !cur.lines.back().empty() && cur.lines[cur.lines.size() - 2].empty()) {
                carry = cur.lines.back(); mv = true; cur.lines.pop_back(); cur.lh.pop_back();
            }
            endPage(false);
            if (mv) { cur.lines.push_back(carry); cur.lh.push_back(L.lineH); used += L.lineH; content = true; }
        }
        if (e.blankSuppress && s.empty() && !content) return;
        cur.lines.push_back(s); cur.lh.push_back(lh); used += lh; content = true;
    }
    void flushCols(std::vector<std::string> &buf) {
        if (buf.empty()) return;
        int n = e.columns, gap = 2, cw = (L.cpl - gap * (n - 1)) / n; (void)cw;
        size_t i = 0;
        while (i < buf.size()) {
            int avail = (int)floor((textH() - used) / L.lineH + 0.001);
            if (avail < 1) { endPage(true); avail = (int)floor(textH() / L.lineH); }
            size_t chunk = std::min(buf.size() - i, (size_t)avail * n);
            int R = (int)((chunk + n - 1) / n);
            for (int r = 0; r < R; r++) {
                std::string row;
                for (int c = 0; c < n; c++) {
                    size_t idx = i + (size_t)c * R + r; std::string cell = idx < i + chunk && idx < buf.size() ? buf[idx] : "";
                    if (c < n - 1) { int pad = cw - visLen(cell); if (pad < 0) pad = 0; cell.append(pad + gap, ' '); }
                    row += cell;
                }
                while (!row.empty() && row.back() == ' ') row.pop_back();
                addLine(row);
            }
            i += chunk;
            if (i < buf.size()) endPage(true);
        }
        buf.clear();
    }
};
}

static bool onOff(const std::string &a, bool def) { std::string u = up(trim(a)); if (u == "ON") return true; if (u == "OFF") return false; return def; }

static void runLines(Builder &B, const std::vector<std::string> &lines, std::vector<std::string> &colBuf) {
    PrintSettings &e = B.e;
    std::vector<std::string> pend;   // paragraph lines awaiting justification decision
    for (size_t i = 0; i < lines.size(); i++) {
        std::string raw = lines[i];
        bool cmd = raw.size() >= 3 && raw[0] == '>' && isalpha((unsigned char)raw[1]) && isalpha((unsigned char)raw[2]);
        if (raw.size() >= 1 && raw[0] == '<') { B.ruler = (int)raw.size() - 1; continue; }   // ruler line (not printed)
        if (!cmd) {
            std::string s = expandTabs(raw);
            int width = B.L.cpl; if (B.ruler > 0 && B.ruler < width) width = B.ruler;
            if (e.columns > 1) width = (B.L.cpl - 2 * (e.columns - 1)) / e.columns;
            std::vector<std::string> parts = wrapLine(s, width);
            bool nextText = i + 1 < lines.size() && !lines[i + 1].empty() && lines[i + 1][0] != '>' && lines[i + 1][0] != '<';
            for (size_t k = 0; k < parts.size(); k++) {
                std::string p = parts[k];
                bool contin = k + 1 < parts.size() || (nextText && !s.empty());
                if (e.justify && contin && !p.empty()) p = justifyTo(p, width);
                if (e.columns > 1) colBuf.push_back(p); else B.addLine(p);
            }
            continue;
        }
        std::string c = up(raw.substr(1, 2)), arg = raw.size() > 3 ? raw.substr(raw[3] == ' ' ? 4 : 3) : "";
        std::string targ = trim(arg);
        if (!colBuf.empty() && (c == "EC" || c == "PA" || c == "OP" || c == "EP")) B.flushCols(colBuf);
        auto sz = [&](double def) { return targ.empty() ? def : parseSize(targ); };
        if (c == "CO" || c == "HY" || c == "FP" || c == "SC" || c == "SL" || c == "TL" || c == "AS" || c == "PS" || c == "MS" || c == "MP" || c == "PQ" || c == "DQ" || c == "SQ" || c == "FX" || c == "PR" || c == "CC" || c == "OC" || c == "RC" || c == "US" || c == "HS" || c == "FS" || c == "NS" || c == "NP" || c == "IP" || c == "DC") {
            if (c == "FP") e.formatWhilePrint = onOff(targ, true);
        }
        else if (c == "TM") { e.tm = sz(1); B.geom(); } else if (c == "BM") { e.bm = sz(1); B.geom(); }
        else if (c == "SM") { e.sm = sz(1); e.em = e.om = -1; B.geom(); B.cur.lm = B.lmFor(B.pageNo); }
        else if (c == "EM") { e.em = sz(1); B.cur.lm = B.lmFor(B.pageNo); } else if (c == "OM") { e.om = sz(1); B.cur.lm = B.lmFor(B.pageNo); }
        else if (c == "HM") e.hm = sz(0.5); else if (c == "FM") e.fm = sz(0.5);
        else if (c == "PL") { double h = sz(e.pageH); if (h > 1) { e.pageH = h; B.geom(); } }
        else if (c == "ZM") { e.tm = e.bm = e.sm = 0; e.em = e.om = -1; B.geom(); }
        else if (c == "LS") { e.lineSpacing = atof(targ.c_str()); if (e.lineSpacing < 0.5) e.lineSpacing = 1; B.geom(); }
        else if (c == "FF") { std::string u = up(targ); e.fontFamily = (u.compare(0, 1, "H") == 0 || u.compare(0, 4, "SANS") == 0 || u.compare(0, 5, "ARIAL") == 0) ? FF_HELVETICA : (u.compare(0, 1, "T") == 0 || u.compare(0, 5, "SERIF") == 0 || u.compare(0, 5, "ROMAN") == 0) ? FF_TIMES : FF_COURIER; }
        else if (c == "RJ") e.justify = onOff(targ, true);
        else if (c == "BL") e.blankSuppress = onOff(targ, true);
        else if (c == "WO") e.widowOrphan = onOff(targ, true);
        else if (c == "LA") { e.landscape = onOff(targ, true); B.geom(); }
        else if (c == "CP") e.continuous = onOff(targ, true);
        else if (c == "NC") e.copies = std::max(1, atoi(targ.c_str()));
        else if (c == "SA") e.startPage = atoi(targ.c_str()); else if (c == "EA") e.endPage = atoi(targ.c_str());
        else if (c == "PE") e.evenOnly = onOff(targ, true); else if (c == "PO") e.oddOnly = onOff(targ, true);
        else if (c == "PN") { int n = atoi(targ.c_str()); if (!B.content) { B.pageNo = n; B.cur.number = n; B.cur.lm = B.lmFor(n); } else B.pageNo = n - 1, B.endPage(true); }
        else if (c == "HE") e.header = arg; else if (c == "FO") e.footer = arg;
        else if (c == "EH") e.evenHeader = arg; else if (c == "OH") e.oddHeader = arg;
        else if (c == "EF") e.evenFooter = arg; else if (c == "OF") e.oddFooter = arg;
        else if (c == "PC") { int n = atoi(targ.c_str()); if (!colBuf.empty()) B.flushCols(colBuf); e.columns = std::max(1, std::min(6, n)); }
        else if (c == "EC") { /* flushed above */ }
        else if (c == "PA") {
            bool cond = !targ.empty();
            if (!cond) { if (B.content) B.endPage(false); }
            else { double rem = (B.textH() - B.used); if (rem <= parseSize(targ, 1.0 / 6.0) * 72.0 + 0.5 * 0) B.endPage(false); }
        }
        else if (c == "OP" || c == "EP") {
            if (B.content) B.endPage(false);
            bool wantOdd = c == "OP"; if (((B.pageNo % 2) == 1) != wantOdd) B.endPage(true);
        }
        else if (c == "CE") {
            std::string t = trim(arg); int w = B.L.cpl; int pad = std::max(0, (w - visLen(t)) / 2);
            if (e.columns > 1) colBuf.push_back(std::string(pad, ' ') + t); else B.addLine(std::string(pad, ' ') + t);
        }
        else if (c == "FN") {
            B.notesN++; std::string note = "[" + std::to_string(B.notesN) + "] " + trim(arg);
            B.cur.notes.push_back(note); B.notesH += B.L.lineH;
            if (!B.cur.lines.empty()) B.cur.lines.back() += "[" + std::to_string(B.notesN) + "]";
        }
        else if (c == "FE" || c == "DE" || c == "EN" || c == "FC") { /* footnote bookkeeping */ }
        else if (c == "IN") {
            if (g_include && B.incDepth < 4) {
                std::string t = g_include(trim(arg)); if (!t.empty()) {
                    B.incDepth++; std::vector<std::string> sub = splitLines(normalizeEol(t)); runLines(B, sub, colBuf); B.incDepth--; }
                else B.L.messages.push_back("Cannot include " + trim(arg));
            }
        }
        else if (c == "DM" || c == "ST" || c == "WT" || c == "CS") B.L.messages.push_back(trim(arg));
        else if (c == "GC" || c == "GI") B.L.messages.push_back("Contents/index generation not available in preview");
        else { /* unknown stored command: consumed, never printed */ }
    }
}

Layout layoutDocument(const std::string &text, const PrintSettings &ps0) {
    Builder B; B.e = ps0; B.geom(); B.pageNo = ps0.pageStart; B.begin();
    std::vector<std::string> msgs;
    std::string t = mergeExpand(normalizeEol(text), &msgs);
    B.L.messages = msgs;
    std::vector<std::string> colBuf;
    runLines(B, splitLines(t), colBuf);
    if (!colBuf.empty()) B.flushCols(colBuf);
    B.endPage(true);
    if (B.L.pages.size() > 1 && B.L.pages.back().lines.empty()) B.L.pages.pop_back();
    B.L.eff = B.e; B.L.eff.pageW = B.L.eff.landscape ? std::max(ps0.pageW, ps0.pageH) : ps0.pageW;
    { double w = B.e.pageW, h = B.e.pageH; if (B.e.landscape && w < h) std::swap(w, h); B.L.eff.pageW = w; B.L.eff.pageH = h; }
    return B.L;
}

std::vector<int> pagesToPrint(const Layout &L, const PrintSettings &ps) {
    std::vector<int> v; int n = (int)L.pages.size();
    int a = std::max(ps.startPage, L.eff.startPage), z = ps.endPage ? ps.endPage : L.eff.endPage;
    bool ev = ps.evenOnly || L.eff.evenOnly, od = ps.oddOnly || L.eff.oddOnly;
    for (int i = 0; i < n; i++) {
        int num = L.pages[i].number;
        if (a > 0 && num < a) continue; if (z > 0 && num > z) continue;
        if (ev && num % 2) continue; if (od && num % 2 == 0) continue;
        v.push_back(i);
    }
    return v;
}

// ---------------------------------------------------------------- renderers
struct Span { std::string t; bool b, i, u; int col; };
static std::vector<Span> spans(const std::string &s) {
    std::vector<Span> v; bool b = false, i = false, u = false; std::string cur; int col = 0, start = 0;
    auto flush = [&]() { if (!cur.empty()) { v.push_back({cur, b, i, u, start}); cur.clear(); } start = col; };
    for (char c : s) {
        if (c == STY_BOLD) { flush(); b = !b; } else if (c == STY_ITALIC) { flush(); i = !i; } else if (c == STY_UNDER) { flush(); u = !u; }
        else { cur += c; col++; }
    }
    flush(); return v;
}
static std::string psEsc(const std::string &s) {
    std::string r; char b[8];
    for (unsigned char c : s) {
        if (c == '(' || c == ')' || c == '\\') { r += '\\'; r += (char)c; }
        else if (c < 0x20 || c >= 0x7F) { snprintf(b, sizeof b, "\\%03o", c); r += b; }
        else r += (char)c;
    }
    return r;
}
std::string renderPS(const Layout &L, const PrintSettings &ps) {
    std::vector<int> pg = pagesToPrint(L, ps);
    const PrintSettings &e = L.eff; double W = e.pageW * 72, H = e.pageH * 72;
    char b[256]; std::string o = "%!PS-Adobe-3.0\n";
    snprintf(b, sizeof b, "%%%%BoundingBox: 0 0 %d %d\n%%%%Creator: AiProText (AmI x64)\n%%%%Title: %s\n%%%%Pages: %d\n%%%%Orientation: %s\n%%%%EndComments\n", (int)W, (int)H, ps.jobTitle.c_str(), (int)pg.size(), e.landscape ? "Landscape" : "Portrait");
    o += b;
    o += "/ISO { dup length dict begin { 1 index /FID ne {def} {pop pop} ifelse } forall /Encoding ISOLatin1Encoding def currentdict end } def\n";
    const int fam = e.fontFamily;
    for (int k = 0; k < 4; k++) { snprintf(b, sizeof b, "/F%d /%s findfont ISO definefont pop\n", k, psFontName(fam, (k & 1) != 0, (k & 2) != 0)); o += b; }
    snprintf(b, sizeof b, "/fs %d def\n", e.fontPt); o += b;
    int idx = 0;
    for (int copy = 0; copy < std::max(1, ps.copies); copy++) for (int pi : pg) {
        const Page &p = L.pages[pi];
        snprintf(b, sizeof b, "%%%%Page: %d %d\n", p.number, ++idx); o += b;
        snprintf(b, sizeof b, "<< /PageSize [%d %d] >> setpagedevice\n", (int)W, (int)H); o += b;
        double x0 = p.lm * 72, y = H - e.tm * 72 - e.fontPt;
        auto emit = [&](const std::string &line, double yy) {
            if (fam != FF_COURIER) {
                for (auto &fr : fragmentLine(line, e, L.charW)) {
                    int f = (fr.b ? 1 : 0) + (fr.i ? 2 : 0);
                    double xx = x0 + fr.x;
                    snprintf(b, sizeof b, "/F%d findfont fs scalefont setfont %.2f %.2f moveto (", f, xx, yy); o += b;
                    o += psEsc(fr.text); o += ") show\n";
                    if (fr.u) { snprintf(b, sizeof b, "newpath %.2f %.2f moveto %.2f %.2f lineto 0.5 setlinewidth stroke\n", xx, yy - 1.5, xx + textWidth(fam, fr.b, fr.i, fr.text, e.fontPt), yy - 1.5); o += b; }
                }
                return;
            }
            for (auto &sp : spans(line)) {
                int f = (sp.b ? 1 : 0) + (sp.i ? 2 : 0);
                double xx = x0 + sp.col * L.charW;
                snprintf(b, sizeof b, "/F%d findfont fs scalefont setfont %.2f %.2f moveto (", f, xx, yy); o += b;
                o += psEsc(sp.t); o += ") show\n";
                if (sp.u) { snprintf(b, sizeof b, "newpath %.2f %.2f moveto %.2f %.2f lineto 0.5 setlinewidth stroke\n", xx, yy - 1.5, xx + sp.t.size() * L.charW, yy - 1.5); o += b; }
            }
        };
        if (!p.header.empty()) emit(expandTabs(p.header), H - e.hm * 72 - e.fontPt);
        for (size_t i = 0; i < p.lines.size(); i++) { emit(p.lines[i], y); y -= p.lh[i]; }
        double ny = e.bm * 72 + (p.notes.size() + (p.footer.empty() ? 0 : 1)) * L.lineH;
        for (auto &n : p.notes) { emit(n, ny - L.lineH * 0 + 0); ny -= L.lineH; }
        if (!p.footer.empty()) emit(expandTabs(p.footer), e.fm * 72);
        o += "showpage\n";
    }
    o += "%%EOF\n";
    return o;
}
std::string renderPDF(const Layout &L, const PrintSettings &ps) {
    std::vector<int> pg = pagesToPrint(L, ps);
    const PrintSettings &e = L.eff; int W = (int)(e.pageW * 72 + 0.5), H = (int)(e.pageH * 72 + 0.5);
    const int fam = e.fontFamily;
    std::vector<std::string> objs; std::string out = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n"; std::vector<size_t> off;
    int np = (int)pg.size() * std::max(1, ps.copies);
    // objects: 1 catalog, 2 pages, 3..6 fonts, then (page, content) pairs
    char b[320];
    std::vector<std::string> pageObjs, contents;
    int pageObjBase = 7;
    std::string kids; int n = 0;
    for (int copy = 0; copy < std::max(1, ps.copies); copy++) for (int pi : pg) {
        const Page &p = L.pages[pi]; std::string c;
        double x0 = p.lm * 72, y = H - e.tm * 72 - e.fontPt;
        auto emit = [&](const std::string &line, double yy) {
            if (fam != FF_COURIER) {
                for (auto &fr : fragmentLine(line, e, L.charW)) {
                    int f = (fr.b ? 1 : 0) + (fr.i ? 2 : 0); double xx = x0 + fr.x;
                    snprintf(b, sizeof b, "BT /F%d %d Tf %.2f %.2f Td (", f + 1, e.fontPt, xx, yy); c += b; c += psEsc(fr.text); c += ") Tj ET\n";
                    if (fr.u) { snprintf(b, sizeof b, "%.2f %.2f %.2f 0.5 re f\n", xx, yy - 2.0, textWidth(fam, fr.b, fr.i, fr.text, e.fontPt)); c += b; }
                }
                return;
            }
            for (auto &sp : spans(line)) {
                int f = (sp.b ? 1 : 0) + (sp.i ? 2 : 0); double xx = x0 + sp.col * L.charW;
                snprintf(b, sizeof b, "BT /F%d %d Tf %.2f %.2f Td (", f + 1, e.fontPt, xx, yy); c += b; c += psEsc(sp.t); c += ") Tj ET\n";
                if (sp.u) { snprintf(b, sizeof b, "%.2f %.2f %.2f 0.5 re f\n", xx, yy - 2.0, sp.t.size() * L.charW); c += b; }
            }
        };
        if (!p.header.empty()) emit(expandTabs(p.header), H - e.hm * 72 - e.fontPt);
        for (size_t i = 0; i < p.lines.size(); i++) { emit(p.lines[i], y); y -= p.lh[i]; }
        double ny = e.bm * 72 + (p.notes.size() + (p.footer.empty() ? 0 : 1)) * L.lineH;
        for (auto &nn : p.notes) { emit(nn, ny); ny -= L.lineH; }
        if (!p.footer.empty()) emit(expandTabs(p.footer), e.fm * 72);
        int po = pageObjBase + n * 2;
        snprintf(b, sizeof b, "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %d %d] /Contents %d 0 R /Resources << /Font << /F1 3 0 R /F2 4 0 R /F3 5 0 R /F4 6 0 R >> >> >>", W, H, po + 1);
        pageObjs.push_back(b); contents.push_back(c);
        snprintf(b, sizeof b, "%d 0 R ", po); kids += b; n++;
    }
    std::vector<std::string> all(6 + (size_t)np * 2 + 1);
    all[1] = "<< /Type /Catalog /Pages 2 0 R >>";
    snprintf(b, sizeof b, "<< /Type /Pages /Kids [%s] /Count %d >>", kids.c_str(), np); all[2] = b;
    for (int k = 0; k < 4; k++) { snprintf(b, sizeof b, "<< /Type /Font /Subtype /Type1 /BaseFont /%s /Encoding /WinAnsiEncoding >>", psFontName(fam, (k & 1) != 0, (k & 2) != 0)); all[3 + k] = b; }
    for (int k = 0; k < np; k++) {
        all[pageObjBase + k * 2] = pageObjs[k];
        snprintf(b, sizeof b, "<< /Length %d >>\nstream\n", (int)contents[k].size());
        all[pageObjBase + k * 2 + 1] = std::string(b) + contents[k] + "endstream";
    }
    int total = 6 + np * 2;
    off.assign(total + 1, 0);
    for (int i = 1; i <= total; i++) { off[i] = out.size(); snprintf(b, sizeof b, "%d 0 obj\n", i); out += b; out += all[i]; out += "\nendobj\n"; }
    size_t xr = out.size();
    snprintf(b, sizeof b, "xref\n0 %d\n0000000000 65535 f \n", total + 1); out += b;
    for (int i = 1; i <= total; i++) { snprintf(b, sizeof b, "%010d 00000 n \n", (int)off[i]); out += b; }
    snprintf(b, sizeof b, "trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n", total + 1, (int)xr); out += b;
    return out;
}
std::string renderPlain(const Layout &L, const PrintSettings &ps) {
    std::string o; bool firstP = true;
    for (int pi : pagesToPrint(L, ps)) {
        const Page &p = L.pages[pi];
        if (!firstP) o += '\f'; firstP = false;
        std::string pad((size_t)std::max(0.0, p.lm * 10 - 2), ' ');
        if (!p.header.empty()) { o += pad + p.header + "\n\n"; }
        for (auto &l : p.lines) { std::string t; for (char c : l) if (c != STY_BOLD && c != STY_ITALIC && c != STY_UNDER) t += c; o += pad + t + "\n"; }
        for (auto &n : p.notes) o += pad + n + "\n";
        if (!p.footer.empty()) o += "\n" + pad + p.footer + "\n";
    }
    return o;
}
std::vector<TextFrag> fragmentLine(const std::string &line, const PrintSettings &ps, double charW) {
    struct VC { char ch; bool b, i, u; };
    std::vector<VC> v; bool b = false, i = false, u = false;
    for (char c : line) {
        if (c == STY_BOLD) b = !b; else if (c == STY_ITALIC) i = !i; else if (c == STY_UNDER) u = !u;
        else v.push_back({c, b, i, u});
    }
    std::vector<TextFrag> out; const int fam = ps.fontFamily; const double pt = ps.fontPt;
    double pos = 0; bool gap = true; int gapCol = 0;
    size_t k = 0, n = v.size();
    while (k < n) {
        if (v[k].ch == ' ') {
            size_t e = k; while (e < n && v[e].ch == ' ') e++;
            if (k == 0 || e - k >= 2 || e == n) { gap = true; gapCol = (int)e; k = e; continue; }
        }
        double x = pos;
        if (gap) {
            x = gapCol * charW;
            if (!out.empty()) { double minx = pos + glyphWidth(fam, out.back().b, out.back().i, ' ') * pt / 1000.0; if (x < minx) x = minx; }
        }
        TextFrag f; f.x = x; f.b = v[k].b; f.i = v[k].i; f.u = v[k].u;
        while (k < n && v[k].b == f.b && v[k].i == f.i && v[k].u == f.u) {
            if (v[k].ch == ' ') { size_t e = k; while (e < n && v[e].ch == ' ') e++; if (e - k >= 2 || e == n) break; }
            f.text += v[k].ch; k++;
        }
        pos = x + textWidth(fam, f.b, f.i, f.text, pt); gap = false;
        if (!f.text.empty()) out.push_back(f);
    }
    return out;
}
std::string stripPrintCommands(const std::string &text) {
    std::string r; for (auto &l : splitLines(text)) { if (l.size() >= 1 && l[0] == '<') continue; if (l.size() >= 3 && l[0] == '>' && isalpha((unsigned char)l[1]) && isalpha((unsigned char)l[2])) continue; r += l; r += '\n'; }
    return r;
}

} // namespace pt
