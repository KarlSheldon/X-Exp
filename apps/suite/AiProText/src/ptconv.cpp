#include "ptconv.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace pt {

const std::vector<FormatInfo> &formats() {
    static const std::vector<FormatInfo> f = {
        {"txt", "Plain text (Latin-1, as ProText)", ".txt", true, true},
        {"utf8", "Plain text (UTF-8)", ".txt", true, true},
        {"cp437", "Plain text (IBM PC / CP437)", ".txt", true, true},
        {"atarist", "Plain text (Atari ST)", ".txt", true, true},
        {"ascii", "Plain text (7-bit ASCII)", ".txt", false, true},
        {"asc", "ASCII text (7-bit, accents folded)", ".asc", true, true},
        {"win1252", "Plain text (Windows ANSI / CP1252)", ".txt", true, true},
        {"iso8859_15", "Plain text (ISO-8859-15, Latin-9)", ".txt", true, true},
        {"cp850", "Plain text (IBM PC / CP850)", ".txt", true, true},
        {"doc", "Microsoft Word .doc (import binary; export RTF)", ".doc", true, true},
        {"rtf", "Rich Text Format", ".rtf", true, true},
        {"html", "HTML", ".html", true, true},
        {"md", "Markdown", ".md", true, true},
        {"ftxt", "IFF FTXT (Amiga standard text)", ".ftxt", true, true},
        {"ws", "WordStar document", ".ws", true, false},
        {"ps", "PostScript (laid out)", ".ps", false, true},
        {"pdf", "PDF (laid out)", ".pdf", false, true},
    };
    return f;
}

// ---------------------------------------------------------------- charsets
static const unsigned char cp437_lo[128] = {  // 0x80..0xFF -> latin1 (0 = none)
    0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,
    0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xA2,0xA3,0xA5,0,0,
    0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,
    '#','#','#','|','+','+','+','+','+','+','|','+','+','+','+','+',
    '+','+','+','+','-','+','+','+','+','+','+','+','+','=','+','+',
    '+','+','+','+','+','+','+','+','+','+','+','#','#','#','#','#',
    0,0xDF,0,0,0,0,0xB5,0,0,0,0,0,0,0,0,0,
    0,0xB1,0,0,0,0,0xF7,0,0xB0,0xB7,0xB7,0,0,0xB2,'#',0xA0};

static const unsigned char cp850_lo[128] = {
    0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,
    0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xF8,0xA3,0xD8,0xD7,'f',
    0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0xAE,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,
    '#','#','#','|','+',0xC1,0xC2,0xC0,0xA9,'+','|','+','+',0xA2,0xA5,'+',
    '+','+','+','+','-','+',0xE3,0xC3,'+','+','+','+','+','=','+',0xA4,
    0xF0,0xD0,0xCA,0xCB,0xC8,'i',0xCD,0xCE,0xCF,'+','+','#','#',0xA6,0xCC,'#',
    0xD3,0xDF,0xD4,0xD2,0xF5,0xD5,0xB5,0xFE,0xDE,0xDA,0xDB,0xD9,0xFD,0xDD,0xAF,0xB4,
    0xAD,0xB1,'=',0xBE,0xB6,0xA7,0xF7,0xB8,0xB0,0xA8,0xB7,0xB9,0xB3,0xB2,'#',0xA0};

// kind: 0 = cp437, 1 = atari ST, 2 = cp850
static const unsigned char *cpTable(int kind) { return kind == 2 ? cp850_lo : cp437_lo; }
static std::string cpToLatin1(const std::string &s, int kind) {
    const unsigned char *t = cpTable(kind);
    std::string r; r.reserve(s.size());
    for (unsigned char c : s) {
        if (c < 0x80) { r += (char)c; continue; }
        unsigned char m = t[c - 0x80];
        if (kind == 1 && c == 0x9E) m = 0xDF;
        r += (char)(m ? m : '?');
    }
    return r;
}
static std::string latin1ToCp(const std::string &s, int kind) {
    static unsigned char rev[3][256]; static bool built[3] = {false, false, false};
    if (!built[kind]) {
        const unsigned char *t = cpTable(kind);
        for (int i = 127; i >= 0; i--) { unsigned char m = t[i]; if (m >= 0x80) rev[kind][m] = (unsigned char)(0x80 + i); }
        if (kind == 1) rev[kind][0xDF] = 0x9E;
        built[kind] = true;
    }
    std::string r; r.reserve(s.size());
    for (unsigned char c : s) {
        if (c < 0x80) r += (char)c;
        else { unsigned char m = rev[kind][c]; r += (char)(m ? m : '?'); }
    }
    return r;
}
static const char *w1252Fold(unsigned char c) {
    switch (c) {
        case 0x80: return "EUR"; case 0x82: return ","; case 0x83: return "f"; case 0x84: return "\""; case 0x85: return "...";
        case 0x86: case 0x87: return "+"; case 0x88: return "^"; case 0x89: return "o/oo"; case 0x8A: return "S"; case 0x8B: return "<";
        case 0x8C: return "OE"; case 0x8E: return "Z"; case 0x91: case 0x92: return "'"; case 0x93: case 0x94: return "\"";
        case 0x95: return "\xB7"; case 0x96: case 0x97: return "-"; case 0x98: return "~"; case 0x99: return "(tm)";
        case 0x9A: return "s"; case 0x9B: return ">"; case 0x9C: return "oe"; case 0x9E: return "z"; case 0x9F: return "Y";
        default: return "?";
    }
}
static std::string win1252ToLatin1(const std::string &s) {
    std::string r;
    for (unsigned char c : s) { if (c >= 0x80 && c <= 0x9F) r += w1252Fold(c); else r += (char)c; }
    return r;
}
static std::string iso15ToLatin1(const std::string &s) {
    std::string r;
    for (unsigned char c : s) {
        switch (c) {
            case 0xA4: r += "EUR"; break; case 0xA6: r += 'S'; break; case 0xA8: r += 's'; break; case 0xB4: r += 'Z'; break;
            case 0xB8: r += 'z'; break; case 0xBC: r += "OE"; break; case 0xBD: r += "oe"; break; case 0xBE: r += 'Y'; break;
            default: r += (char)c;
        }
    }
    return r;
}
// internal Latin-1 -> single-byte set that is Latin-1 except for the listed code points ('?')
static std::string latin1ToSingle(const std::string &s, bool iso15) {
    std::string r; r.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 0x80 && c <= 0x9F) r += '?';
        else if (iso15 && (c == 0xA4 || c == 0xA6 || c == 0xA8 || c == 0xB4 || c == 0xB8 || c == 0xBC || c == 0xBD || c == 0xBE)) r += '?';
        else r += (char)c;
    }
    return r;
}
static std::string cpToUtf8(unsigned cp) {
    std::string o;
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
    else { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    return o;
}
static std::string latin1ToUtf8(const std::string &s) { std::string r; for (unsigned char c : s) r += cpToUtf8(c); return r; }
static std::string foldCp(unsigned cp) {
    switch (cp) {
        case 0x2013: case 0x2014: case 0x2212: return "-";
        case 0x2018: case 0x2019: case 0x201A: return "'";
        case 0x201C: case 0x201D: case 0x201E: return "\"";
        case 0x2026: return "..."; case 0x20AC: return "EUR"; case 0x2022: return "\xB7"; case 0x2122: return "(tm)";
        case 0x0152: return "OE"; case 0x0153: return "oe"; case 0x0160: return "S"; case 0x0161: return "s";
        case 0x2192: return "->"; case 0x2190: return "<-";
        default: return "?";
    }
}
static std::string utf8ToLatin1(const std::string &s) {
    std::string r;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        if (c < 0x80) { r += (char)c; i++; continue; }
        unsigned cp = 0; int n = 0;
        if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 1; } else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 3; } else { r += (char)c; i++; continue; }
        bool ok = true; for (int k = 1; k <= n; k++) { if (i + k >= s.size() || (s[i + k] & 0xC0) != 0x80) { ok = false; break; } cp = (cp << 6) | (s[i + k] & 0x3F); }
        if (!ok) { r += (char)c; i++; continue; }
        i += n + 1;
        if (cp < 0x100) r += (char)cp; else r += foldCp(cp);
    }
    return r;
}
bool looksUtf8(const std::string &s) {
    bool any = false;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        if (c < 0x80) { i++; continue; }
        int n = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        if (n < 0 || i + n >= s.size()) return false;
        for (int k = 1; k <= n; k++) if ((s[i + k] & 0xC0) != 0x80) return false;
        any = true; i += n + 1;
    }
    return any;
}
static std::string toAscii(const std::string &s) {
    static const char *tr[] = {"A","A","A","A","Ae","A","AE","C","E","E","E","E","I","I","I","I","D","N","O","O","O","O","Oe","x","O","U","U","U","Ue","Y","Th","ss",
                               "a","a","a","a","ae","a","ae","c","e","e","e","e","i","i","i","i","d","n","o","o","o","o","oe","/","o","u","u","u","ue","y","th","y"};
    std::string r;
    for (unsigned char c : s) {
        if (c < 0x80) r += (char)c;
        else if (c >= 0xC0) r += tr[c - 0xC0];
        else if (c == 0xA0) r += ' ';
        else if (c == 0xA3) r += "GBP";
        else if (c == 0xA9) r += "(c)";
        else r += '?';
    }
    return r;
}
static std::string csNorm(const std::string &c) {
    if (c == "asc") return "ascii"; if (c == "txt" || c == "iso8859_1" || c == "iso-8859-1") return "latin1";
    if (c == "cp1252" || c == "ansi") return "win1252"; if (c == "latin9" || c == "iso-8859-15") return "iso8859_15";
    if (c == "cp1250" ) return "win1252";
    return c;
}
std::string convertCharset(const std::string &s, const std::string &from0, const std::string &to0) {
    std::string from = csNorm(from0), to = csNorm(to0);
    if (from == to) return s;
    std::string l1;
    if (from == "utf8") l1 = utf8ToLatin1(s);
    else if (from == "cp437") l1 = cpToLatin1(s, 0);
    else if (from == "atarist") l1 = cpToLatin1(s, 1);
    else if (from == "cp850") l1 = cpToLatin1(s, 2);
    else if (from == "win1252") l1 = win1252ToLatin1(s);
    else if (from == "iso8859_15") l1 = iso15ToLatin1(s);
    else l1 = s;
    if (to == "utf8") return latin1ToUtf8(l1);
    if (to == "cp437") return latin1ToCp(l1, 0);
    if (to == "atarist") return latin1ToCp(l1, 1);
    if (to == "cp850") return latin1ToCp(l1, 2);
    if (to == "ascii") return toAscii(l1);
    if (to == "win1252") return latin1ToSingle(l1, false);
    if (to == "iso8859_15") return latin1ToSingle(l1, true);
    return l1;
}
std::string normalizeEol(const std::string &s) {
    std::string r; r.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\r') { r += '\n'; if (i + 1 < s.size() && s[i + 1] == '\n') i++; } else r += s[i];
    }
    return r;
}
std::string applyEol(const std::string &s, const std::string &eol) {
    if (eol == "\n") return s;
    std::string r; for (char c : s) { if (c == '\n') r += eol; else r += c; } return r;
}
std::string detectEol(const std::string &s) {
    size_t p = s.find_first_of("\r\n");
    if (p == std::string::npos) return "\n";
    if (s[p] == '\n') return "\n";
    return (p + 1 < s.size() && s[p + 1] == '\n') ? "\r\n" : "\r";
}

// ---------------------------------------------------------------- HTML helpers
static const char *const ent_names[96] = {"nbsp","iexcl","cent","pound","curren","yen","brvbar","sect","uml","copy","ordf","laquo","not","shy","reg","macr",
    "deg","plusmn","sup2","sup3","acute","micro","para","middot","cedil","sup1","ordm","raquo","frac14","frac12","frac34","iquest",
    "Agrave","Aacute","Acirc","Atilde","Auml","Aring","AElig","Ccedil","Egrave","Eacute","Ecirc","Euml","Igrave","Iacute","Icirc","Iuml",
    "ETH","Ntilde","Ograve","Oacute","Ocirc","Otilde","Ouml","times","Oslash","Ugrave","Uacute","Ucirc","Uuml","Yacute","THORN","szlig",
    "agrave","aacute","acirc","atilde","auml","aring","aelig","ccedil","egrave","eacute","ecirc","euml","igrave","iacute","icirc","iuml",
    "eth","ntilde","ograve","oacute","ocirc","otilde","ouml","divide","oslash","ugrave","uacute","ucirc","uuml","yacute","thorn","yuml"};

static std::string htmlEsc(const std::string &s) {
    std::string r;
    for (unsigned char c : s) {
        if (c == '&') r += "&amp;"; else if (c == '<') r += "&lt;"; else if (c == '>') r += "&gt;"; else if (c == '"') r += "&quot;";
        else if (c >= 0xA0) { r += '&'; r += ent_names[c - 0xA0]; r += ';'; }
        else r += (char)c;
    }
    return r;
}
static std::string decodeEntity(const std::string &e) {
    if (e.empty()) return "";
    if (e[0] == '#') {
        long v = (e.size() > 1 && (e[1] == 'x' || e[1] == 'X')) ? strtol(e.c_str() + 2, nullptr, 16) : strtol(e.c_str() + 1, nullptr, 10);
        if (v < 0x100) return std::string(1, (char)v);
        return foldCp((unsigned)v);
    }
    if (e == "amp") return "&"; if (e == "lt") return "<"; if (e == "gt") return ">"; if (e == "quot") return "\""; if (e == "apos") return "'";
    for (int i = 0; i < 96; i++) if (e == ent_names[i]) return std::string(1, (char)(0xA0 + i));
    if (e == "ndash" || e == "mdash") return "-"; if (e == "hellip") return "..."; if (e == "lsquo" || e == "rsquo") return "'";
    if (e == "ldquo" || e == "rdquo") return "\"";
    return "";
}

// ---------------------------------------------------------------- export
static std::string expRtf(const std::string &t, const std::string &title) {
    std::string r = "{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl{\\f0\\fmodern Courier New;}}";
    if (!title.empty()) r += "{\\info{\\title " + title + "}}";
    r += "\\f0\\fs22\\pard ";
    bool b = false, i = false, u = false;
    char buf[8];
    for (unsigned char c : t) {
        if (c == (unsigned char)STY_BOLD) { r += b ? "\\b0 " : "\\b "; b = !b; }
        else if (c == (unsigned char)STY_ITALIC) { r += i ? "\\i0 " : "\\i "; i = !i; }
        else if (c == (unsigned char)STY_UNDER) { r += u ? "\\ulnone " : "\\ul "; u = !u; }
        else if (c == '\n') r += "\\par\n";
        else if (c == '\t') r += "\\tab ";
        else if (c == '\\' || c == '{' || c == '}') { r += '\\'; r += (char)c; }
        else if (c >= 0x80) { snprintf(buf, sizeof buf, "\\'%02x", c); r += buf; }
        else if (c >= 0x20) r += (char)c;
    }
    r += "\\par\n}";
    return r;
}
static std::string expHtml(const std::string &t, const std::string &title) {
    std::string r = "<!DOCTYPE html>\n<html><head><meta charset=\"iso-8859-1\"><title>" + htmlEsc(title.empty() ? "Document" : title) +
                    "</title></head>\n<body>\n<p>";
    bool b = false, i = false, u = false; size_t n = t.size();
    for (size_t k = 0; k < n; k++) {
        unsigned char c = t[k];
        if (c == (unsigned char)STY_BOLD) { r += b ? "</b>" : "<b>"; b = !b; }
        else if (c == (unsigned char)STY_ITALIC) { r += i ? "</i>" : "<i>"; i = !i; }
        else if (c == (unsigned char)STY_UNDER) { r += u ? "</u>" : "<u>"; u = !u; }
        else if (c == '\n') {
            if (k + 1 < n && t[k + 1] == '\n') { while (k + 1 < n && t[k + 1] == '\n') k++; r += "</p>\n<p>"; }
            else r += "<br>\n";
        } else if (c == '\t') r += "&nbsp;&nbsp;&nbsp;&nbsp;";
        else if (c == ' ' && k + 1 < n && t[k + 1] == ' ') r += "&nbsp;";
        else r += htmlEsc(std::string(1, (char)c));
    }
    if (b) r += "</b>"; if (i) r += "</i>"; if (u) r += "</u>";
    r += "</p>\n</body></html>\n";
    return r;
}
static std::string expMd(const std::string &t) {
    std::string r; bool b = false, i = false;
    for (unsigned char c : t) {
        if (c == (unsigned char)STY_BOLD) { r += "**"; b = !b; }
        else if (c == (unsigned char)STY_ITALIC) { r += "*"; i = !i; }
        else if (c == (unsigned char)STY_UNDER) { /* no markdown underline */ }
        else r += (char)c;
    }
    if (b) r += "**"; if (i) r += "*";
    return r;
}
static std::string stripStyles(const std::string &t) { std::string r; for (char c : t) if (c != STY_BOLD && c != STY_ITALIC && c != STY_UNDER) r += c; return r; }
static void be32(std::string &s, unsigned v) { s += (char)(v >> 24); s += (char)(v >> 16); s += (char)(v >> 8); s += (char)v; }
static std::string expFtxt(const std::string &t) {
    std::string txt = stripStyles(t);
    std::string chrs = "CHRS"; be32(chrs, (unsigned)txt.size()); chrs += txt; if (txt.size() & 1) chrs += '\0';
    std::string r = "FORM"; be32(r, (unsigned)(4 + chrs.size())); r += "FTXT"; r += chrs; return r;
}
std::string exportAs(const std::string &fmt, const std::string &text, const std::string &title, int) {
    if (fmt == "rtf" || fmt == "doc") return expRtf(text, title);   // "doc": RTF payload, Word opens it
    if (fmt == "html") return expHtml(text, title);
    if (fmt == "md") return expMd(text);
    if (fmt == "ftxt") return expFtxt(text);
    std::string p = stripStyles(text);
    if (fmt == "utf8" || fmt == "cp437" || fmt == "atarist" || fmt == "ascii" || fmt == "asc" || fmt == "win1252" || fmt == "iso8859_15" || fmt == "cp850")
        return convertCharset(p, "latin1", fmt);
    return p;   // txt / latin1
}

// ---------------------------------------------------------------- import
static std::string impRtf(const std::string &d) {
    std::string out; bool b = false, i = false, u = false;
    struct St { bool skip; bool b, i, u; };
    std::vector<St> stk; bool skip = false;
    size_t n = d.size();
    auto setStyle = [&](bool &cur, bool want, char code) { if (cur != want) { out += code; cur = want; } };
    for (size_t k = 0; k < n; k++) {
        char c = d[k];
        if (c == '{') { stk.push_back({skip, b, i, u}); }
        else if (c == '}') { if (!stk.empty()) { St s = stk.back(); stk.pop_back(); skip = s.skip; if (!skip) { setStyle(b, s.b, STY_BOLD); setStyle(i, s.i, STY_ITALIC); setStyle(u, s.u, STY_UNDER); } } }
        else if (c == '\\') {
            if (k + 1 >= n) break;
            char e = d[k + 1];
            if (e == '\\' || e == '{' || e == '}') { if (!skip) out += e; k++; }
            else if (e == '\'') { if (k + 3 < n) { if (!skip) out += (char)strtol(d.substr(k + 2, 2).c_str(), nullptr, 16); k += 3; } }
            else if (e == '*') { skip = true; k++; }
            else if (e == '~') { if (!skip) out += (char)0xA0; k++; }
            else if (isalpha((unsigned char)e)) {
                size_t s = k + 1, w = s; while (w < n && isalpha((unsigned char)d[w])) w++;
                std::string word = d.substr(s, w - s); bool neg = false; long val = -1;
                if (w < n && (d[w] == '-' || isdigit((unsigned char)d[w]))) { if (d[w] == '-') { neg = true; w++; } size_t ds = w; while (w < n && isdigit((unsigned char)d[w])) w++; val = strtol(d.substr(ds, w - ds).c_str(), nullptr, 10); if (neg) val = -val; }
                if (w < n && d[w] == ' ') w++;
                k = w - 1;
                if (word == "fonttbl" || word == "colortbl" || word == "stylesheet" || word == "info" || word == "pict" || word == "header" || word == "footer") skip = true;
                else if (skip) {}
                else if (word == "par" || word == "line" || word == "sect") out += '\n';
                else if (word == "tab") out += '\t';
                else if (word == "b") setStyle(b, val != 0, STY_BOLD);
                else if (word == "i") setStyle(i, val != 0, STY_ITALIC);
                else if (word == "ul") setStyle(u, true, STY_UNDER);
                else if (word == "ulnone") setStyle(u, false, STY_UNDER);
                else if (word == "u" && val >= 0) { out += val < 0x100 ? std::string(1, (char)val) : foldCp((unsigned)val); if (k + 1 < n && d[k + 1] == '?') k++; }
                else if (word == "emdash" || word == "endash") out += '-';
                else if (word == "lquote" || word == "rquote") out += '\'';
                else if (word == "ldblquote" || word == "rdblquote") out += '"';
            } else k++;
        }
        else if (c == '\r' || c == '\n') {}
        else if (!skip) out += c;
    }
    while (!out.empty() && out.back() == '\n') out.pop_back();
    out += '\n';
    return out;
}
static std::string impHtml(const std::string &d) {
    std::string out; bool pre = false, skip = false, lastSpace = true; size_t n = d.size();
    auto nl = [&]() { while (!out.empty() && out.back() == ' ') out.pop_back(); if (out.empty() || out.back() != '\n') out += '\n'; lastSpace = true; };
    auto para = [&]() { nl(); if (out.size() < 2 || out[out.size() - 2] != '\n') out += '\n'; };
    for (size_t k = 0; k < n; k++) {
        char c = d[k];
        if (c == '<') {
            size_t e = d.find('>', k); if (e == std::string::npos) break;
            std::string tag = d.substr(k + 1, e - k - 1); k = e;
            if (tag.compare(0, 3, "!--") == 0) { size_t ce = d.find("-->", k); if (ce == std::string::npos) break; k = ce + 2; continue; }
            bool close = !tag.empty() && tag[0] == '/'; if (close) tag.erase(0, 1);
            std::string nm; for (char ch : tag) { if (isalnum((unsigned char)ch)) nm += (char)tolower(ch); else break; }
            if (nm == "script" || nm == "style" || nm == "head") skip = !close;
            else if (skip) {}
            else if (nm == "br") nl();
            else if (nm == "p" || nm == "div" || nm[0] == 'h' && nm.size() == 2 && isdigit((unsigned char)nm[1]) || nm == "table" || nm == "ul" || nm == "ol" || nm == "blockquote") { close ? para() : para(); }
            else if (nm == "li") { if (!close) { nl(); out += "* "; } }
            else if (nm == "tr") nl();
            else if (nm == "td" || nm == "th") { if (close) { out += '\t'; } }
            else if (nm == "pre") pre = !close;
            else if (nm == "b" || nm == "strong") out += STY_BOLD;
            else if (nm == "i" || nm == "em") out += STY_ITALIC;
            else if (nm == "u") out += STY_UNDER;
        } else if (skip) {}
        else if (c == '&') {
            size_t e = d.find(';', k);
            if (e != std::string::npos && e - k < 10) { out += decodeEntity(d.substr(k + 1, e - k - 1)); k = e; lastSpace = false; } else { out += '&'; lastSpace = false; }
        } else if (pre) out += c;
        else if (isspace((unsigned char)c)) { if (!lastSpace) { out += ' '; lastSpace = true; } }
        else { out += c; lastSpace = false; }
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    out += '\n';
    return out;
}
static std::string impMd(const std::string &d) {
    std::string out; size_t n = d.size(); bool bold = false, ital = false;
    size_t k = 0; bool bol = true;
    while (k < n) {
        char c = d[k];
        if (bol && c == '#') { while (k < n && d[k] == '#') k++; while (k < n && d[k] == ' ') k++; bol = false; continue; }
        if (c == '*' && k + 1 < n && d[k + 1] == '*') { out += STY_BOLD; bold = !bold; k += 2; bol = false; continue; }
        if (c == '*' || c == '_') { if (k + 1 < n && !isspace((unsigned char)d[k + 1]) || ital) { out += STY_ITALIC; ital = !ital; k++; bol = false; continue; } }
        if (c == '`') { k++; continue; }
        if (c == '[') {
            size_t e = d.find(']', k);
            if (e != std::string::npos && e + 1 < n && d[e + 1] == '(') {
                size_t pe = d.find(')', e);
                if (pe != std::string::npos) { out += d.substr(k + 1, e - k - 1) + " (" + d.substr(e + 2, pe - e - 2) + ")"; k = pe + 1; bol = false; continue; }
            }
        }
        out += c; bol = c == '\n'; k++;
    }
    if (bold) out += STY_BOLD; if (ital) out += STY_ITALIC;
    return out;
}
static std::string impFtxt(const std::string &d) {
    std::string out; size_t p = 12;
    if (d.size() < 12 || d.compare(0, 4, "FORM") != 0 || d.compare(8, 4, "FTXT") != 0) return d;
    while (p + 8 <= d.size()) {
        unsigned len = ((unsigned char)d[p + 4] << 24) | ((unsigned char)d[p + 5] << 16) | ((unsigned char)d[p + 6] << 8) | (unsigned char)d[p + 7];
        if (d.compare(p, 4, "CHRS") == 0 && p + 8 + len <= d.size()) out += d.substr(p + 8, len);
        p += 8 + len + (len & 1);
    }
    return out;
}
static std::string impWs(const std::string &d) {
    std::string out;
    for (unsigned char c : d) {
        unsigned char x = c & 0x7F;
        if (x == 0x02) out += STY_BOLD; else if (x == 0x13) out += STY_UNDER; else if (x == 0x19) out += STY_ITALIC;
        else if (x == '\r') {} else if (x == 0x0E || x == 0x0F || x == 0x1A) {}
        else out += (char)x;
    }
    out = normalizeEol(out);
    std::string r; size_t p = 0;
    while (p < out.size()) {
        size_t e = out.find('\n', p); if (e == std::string::npos) e = out.size();
        std::string l = out.substr(p, e - p);
        if (l.size() >= 3 && l[0] == '.' && isalpha((unsigned char)l[1]) && isalpha((unsigned char)l[2])) l[0] = '>';
        r += l; if (e < out.size()) r += '\n'; p = e + 1;
    }
    return r;
}
// ---------------------------------------------------------------- Word 97-2003 .doc (OLE2 compound file)
static bool inb(const std::string &d, size_t off, size_t n) { return off <= d.size() && n <= d.size() - off; }
static unsigned r16(const std::string &d, size_t o) { return inb(d, o, 2) ? ((unsigned char)d[o] | ((unsigned)(unsigned char)d[o + 1] << 8)) : 0; }
static unsigned r32(const std::string &d, size_t o) { return inb(d, o, 4) ? (r16(d, o) | (r16(d, o + 2) << 16)) : 0; }

namespace {
struct Cfb {
    const std::string &d;
    unsigned ssz = 512, mssz = 64, cutoff = 4096;
    std::vector<unsigned> fat, mfat; std::string mini;
    struct Ent { std::string name; int type; unsigned start, size; };
    std::vector<Ent> ents;
    explicit Cfb(const std::string &data) : d(data) {}
    std::string chain(unsigned start, size_t maxBytes) const {
        std::string out; unsigned sec = start; size_t guard = fat.size() + 2;
        while (sec < 0xFFFFFFFAu && sec < fat.size() && guard-- && out.size() < maxBytes) {
            size_t off = ((size_t)sec + 1) * ssz;
            if (off >= d.size()) break;
            size_t n = std::min<size_t>(ssz, d.size() - off);
            out.append(d, off, n);
            if (n < ssz) break;
            sec = fat[sec];
        }
        if (out.size() > maxBytes) out.resize(maxBytes);
        return out;
    }
    std::string miniChain(unsigned start, size_t maxBytes) const {
        std::string out; unsigned sec = start; size_t guard = mfat.size() + 2;
        while (sec < 0xFFFFFFFAu && sec < mfat.size() && guard-- && out.size() < maxBytes) {
            size_t off = (size_t)sec * mssz;
            if (off >= mini.size()) break;
            size_t n = std::min<size_t>(mssz, mini.size() - off);
            out.append(mini, off, n);
            sec = mfat[sec];
        }
        if (out.size() > maxBytes) out.resize(maxBytes);
        return out;
    }
    bool parse() {
        if (d.size() < 512 || memcmp(d.data(), "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8) != 0) return false;
        unsigned sh = r16(d, 0x1E), msh = r16(d, 0x20);
        if (sh != 9 && sh != 12) return false;
        if (msh < 4 || msh > 9) return false;
        ssz = 1u << sh; mssz = 1u << msh; cutoff = r32(d, 0x38);
        unsigned nFat = r32(d, 0x2C), dirStart = r32(d, 0x30), mfStart = r32(d, 0x3C), nMf = r32(d, 0x40), difStart = r32(d, 0x44), nDif = r32(d, 0x48);
        std::vector<unsigned> fatSecs;
        for (int i = 0; i < 109; i++) { unsigned v = r32(d, 0x4C + i * 4); if (v < 0xFFFFFFFAu) fatSecs.push_back(v); }
        unsigned ds = difStart;
        for (unsigned i = 0; i < nDif && i < 4096 && ds < 0xFFFFFFFAu; i++) {
            size_t off = ((size_t)ds + 1) * ssz; if (!inb(d, off, ssz)) break;
            for (unsigned k = 0; k < ssz / 4 - 1; k++) { unsigned v = r32(d, off + k * 4); if (v < 0xFFFFFFFAu) fatSecs.push_back(v); }
            ds = r32(d, off + ssz - 4);
        }
        (void)nFat;
        for (unsigned fs : fatSecs) {
            size_t off = ((size_t)fs + 1) * ssz; if (!inb(d, off, ssz)) continue;
            for (unsigned k = 0; k < ssz / 4; k++) fat.push_back(r32(d, off + k * 4));
            if (fat.size() > 8u * 1024 * 1024) break;
        }
        if (fat.empty()) return false;
        std::string dir = chain(dirStart, (size_t)d.size());
        for (size_t o = 0; o + 128 <= dir.size(); o += 128) {
            unsigned nl = r16(dir, o + 64); Ent e; e.type = (unsigned char)dir[o + 66];
            if (nl < 2 || nl > 64) { e.type = 0; }
            else for (unsigned k = 0; k + 2 <= nl; k += 2) { unsigned ch = r16(dir, o + k); if (ch) e.name += ch < 0x80 ? (char)ch : '?'; }
            e.start = r32(dir, o + 116); e.size = r32(dir, o + 120);
            ents.push_back(e);
        }
        if (ents.empty() || ents[0].type != 5) return false;
        mfat.clear();
        if (nMf) { std::string m = chain(mfStart, (size_t)nMf * ssz); for (size_t o = 0; o + 4 <= m.size(); o += 4) mfat.push_back(r32(m, o)); }
        mini = chain(ents[0].start, ents[0].size);
        return true;
    }
    bool stream(const char *name, std::string &out) const {
        for (size_t i = 1; i < ents.size(); i++) {
            if (ents[i].type != 2) continue;
            const std::string &n = ents[i].name;
            if (n.size() != strlen(name)) continue;
            bool eq = true; for (size_t k = 0; k < n.size(); k++) if (tolower((unsigned char)n[k]) != tolower((unsigned char)name[k])) eq = false;
            if (!eq) continue;
            out = ents[i].size < cutoff ? miniChain(ents[i].start, ents[i].size) : chain(ents[i].start, ents[i].size);
            return true;
        }
        return false;
    }
};
}

// Decode a run of Word text code units (8-bit cp1252 or UTF-16) into raw Latin-1-ish text; applies the field state machine.
namespace {
struct WordDec {
    std::string out; std::vector<unsigned char> fields; int notResult = 0; int over = 0;
    void unit(unsigned u, bool wide) {
        switch (u) {
            case 0x13: if (fields.size() < 256) { fields.push_back(0); notResult++; } else over++; return;
            case 0x14: if (!fields.empty() && over == 0 && !fields.back()) { fields.back() = 1; notResult--; } return;
            case 0x15: if (over > 0) over--; else if (!fields.empty()) { if (!fields.back()) notResult--; fields.pop_back(); } return;
        }
        if (notResult > 0) return;
        if (u == 0x0D || u == 0x0B || u == 0x0A) out += '\n';
        else if (u == 0x07) out += '\a';
        else if (u == 0x0C) out += '\f';
        else if (u == 0x09) out += '\t';
        else if (u == 0x1E) out += '-';
        else if (u < 0x20) {}
        else if (u < 0x80 || (u >= 0xA0 && u < 0x100)) out += (char)u;
        else if (!wide) out += w1252Fold((unsigned char)u);
        else if (u >= 0x80 && u < 0xA0) out += w1252Fold((unsigned char)u);
        else if (u >= 0xDC00 && u <= 0xDFFF) {}
        else if (u >= 0x2028 && u <= 0x2029) out += '\n';
        else out += foldCp(u);
    }
};
}

std::string wordDocToText(const std::string &data, bool *ok) {
    if (ok) *ok = false;
    Cfb cf(data);
    if (!cf.parse()) return "";
    std::string wd;
    if (!cf.stream("WordDocument", wd) || wd.size() < 0x40) return "";
    unsigned ident = r16(wd, 0), nFib = r16(wd, 2), flags = r16(wd, 10);
    if (ident != 0xA5EC && ident != 0xA5DC) return "";
    if (flags & 0x0100) return "";   // encrypted
    unsigned ccp = nFib >= 0xC1 ? r32(wd, 0x4C) : 0;
    unsigned long limit = ccp ? ccp : 0xFFFFFFFFul;
    WordDec dec; bool any = false;
    if (nFib >= 0xC1 && wd.size() >= 0x1AA) {
        std::string tbl;
        bool have = cf.stream((flags & 0x0200) ? "1Table" : "0Table", tbl);
        if (!have) have = cf.stream((flags & 0x0200) ? "0Table" : "1Table", tbl);
        unsigned fcClx = r32(wd, 0x1A2), lcbClx = r32(wd, 0x1A6);
        if (have && lcbClx >= 5 && inb(tbl, fcClx, lcbClx)) {
            size_t p = fcClx, end = (size_t)fcClx + lcbClx;
            while (p + 5 <= end) {
                unsigned char t = (unsigned char)tbl[p];
                if (t == 1) { p += 3 + r16(tbl, p + 1); continue; }
                if (t != 2) break;
                unsigned lcb = r32(tbl, p + 1); size_t plc = p + 5;
                if (lcb < 16 || !inb(tbl, plc, lcb)) break;
                size_t n = (lcb - 4) / 12;
                for (size_t i = 0; i < n; i++) {
                    unsigned c0 = r32(tbl, plc + 4 * i), c1 = r32(tbl, plc + 4 * (i + 1));
                    unsigned fc = r32(tbl, plc + 4 * (n + 1) + 8 * i + 2);
                    if (c1 <= c0 || c0 >= limit) continue;
                    if (c1 > limit) c1 = (unsigned)limit;
                    size_t len = c1 - c0;
                    bool comp = (fc & 0x40000000u) != 0; size_t off = comp ? (size_t)((fc & 0x3FFFFFFFu) / 2) : (size_t)fc;
                    if (!inb(wd, off, 0)) continue;
                    size_t avail = wd.size() - off; size_t bytes = comp ? len : len * 2;
                    if (bytes > avail) { bytes = avail; len = comp ? avail : avail / 2; }
                    for (size_t k = 0; k < len; k++) dec.unit(comp ? (unsigned char)wd[off + k] : r16(wd, off + 2 * k), !comp);
                    any = true;
                }
                break;
            }
        }
    }
    if (!any) {   // pre-Word97 / no usable piece table: contiguous 8-bit text between fcMin and fcMac
        unsigned fcMin = r32(wd, 0x18), fcMac = r32(wd, 0x1C);
        if (fcMac > fcMin && inb(wd, fcMin, 0)) {
            size_t len = std::min<size_t>(fcMac - fcMin, wd.size() - fcMin);
            if (ccp && len > ccp) len = ccp;
            for (size_t k = 0; k < len; k++) dec.unit((unsigned char)wd[fcMin + k], false);
            any = true;
        }
    }
    if (!any) return "";
    std::string r; r.reserve(dec.out.size());
    for (size_t i = 0; i < dec.out.size(); i++) {
        char c = dec.out[i];
        if (c == '\a') { if (i + 1 < dec.out.size() && dec.out[i + 1] == '\a') { r += '\n'; i++; } else r += '\t'; }
        else r += c;
    }
    if (ok) *ok = true;
    return r;
}

// ---------------------------------------------------------------- charset list / detection
const std::vector<CharsetInfo> &charsets() {
    static const std::vector<CharsetInfo> v = {
        {"ascii", "ASCII (7-bit)"}, {"win1252", "Windows ANSI (CP1252)"}, {"latin1", "ISO-8859-1 Latin-1 (Amiga)"},
        {"iso8859_15", "ISO-8859-15 Latin-9 (with Euro)"}, {"utf8", "UTF-8 (Unicode)"}, {"cp437", "IBM PC CP437"},
        {"cp850", "IBM PC CP850 (Western Europe)"}, {"atarist", "Atari ST"},
    };
    return v;
}

static bool guessLess(const CharsetGuess &a, const CharsetGuess &b) { return a.score > b.score; }
std::vector<CharsetGuess> detectCharset(const std::string &d) {
    std::vector<CharsetGuess> v;
    size_t hi = 0, c1 = 0, c1smart = 0, c1undef = 0, box = 0, lower = 0, seqs = 0, bad = 0, euro = 0;
    for (unsigned char c : d) {
        if (c < 0x80) continue;
        hi++;
        if (c <= 0x9F) { c1++; if (c == 0x80 || c == 0x85 || (c >= 0x91 && c <= 0x97) || c == 0x99) c1smart++; if (c == 0x81 || c == 0x8D || c == 0x8F || c == 0x90 || c == 0x9D) c1undef++; }
        if (c >= 0xB0 && c <= 0xDF) box++;
        if (c >= 0xE0) lower++;
        if (c == 0xA4) euro++;
    }
    for (size_t i = 0; i < d.size();) {   // UTF-8 validity
        unsigned char c = d[i];
        if (c < 0x80) { i++; continue; }
        int n = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
        bool good = n > 0 && c >= 0xC2 && c <= 0xF4;
        if (good) for (int k = 1; k <= n; k++) if (i + k >= d.size() || ((unsigned char)d[i + k] & 0xC0) != 0x80) { good = false; break; }
        if (good) { seqs++; i += n + 1; } else { bad++; i++; }
    }
    if (hi == 0) { v.push_back({"ascii", 100, "pure 7-bit text"}); v.push_back({"latin1", 50, "identical for 7-bit data"}); v.back().score = 40; return v; }
    char nb[96];
    // UTF-8
    { CharsetGuess g; g.id = "utf8";
      if (seqs > 0 && bad == 0) { g.score = seqs >= 3 ? 98 : 90; snprintf(nb, sizeof nb, "valid UTF-8 sequences: %u", (unsigned)seqs); g.note = nb; }
      else if (seqs > 0) { g.score = 25; snprintf(nb, sizeof nb, "valid UTF-8 sequences: %u, invalid bytes: %u", (unsigned)seqs, (unsigned)bad); g.note = nb; }
      else { g.score = 2; g.note = "no valid UTF-8 sequences"; }
      v.push_back(g); }
    size_t hb = hi;
    bool boxy = box >= 3 && box * 2 >= hb;
    // CP437
    int s437 = 20; std::string n437 = "accented letters possible";
    if (boxy) { s437 = 85; snprintf(nb, sizeof nb, "box-drawing bytes (B0-DF): %u", (unsigned)box); n437 = nb; }
    else if (c1 > 0 && c1smart == 0 && c1undef == 0) { s437 = 55; n437 = "accent bytes in 80-9F, no typographic quotes"; }
    if (bad == 0 && seqs > 0) s437 = 5;
    v.push_back({"cp437", s437, n437});
    v.push_back({"cp850", boxy ? s437 - 8 : s437 - 10, "like CP437 with more Latin letters"});
    // Windows 1252
    int s1252; std::string n1252;
    if (c1 > 0 && c1undef == 0) { s1252 = 40 + (int)(50 * c1smart / c1); n1252 = c1smart ? "typographic quotes/dashes in 80-9F" : "bytes 80-9F present"; if (boxy) s1252 -= 25; }
    else if (c1 > 0) { s1252 = 15; n1252 = "undefined bytes in 80-9F"; }
    else { s1252 = 35; n1252 = "no 80-9F bytes (same as Latin-1)"; }
    if (bad == 0 && seqs > 0) s1252 = 5;
    v.push_back({"win1252", s1252, n1252});
    // Latin-1 / Latin-9
    int sl1 = c1 > 0 ? 12 : 50; std::string nl1 = c1 ? "unexpected control bytes 80-9F" : "A0-FF accented letters (Amiga / ISO-8859-1)";
    if (c1 == 0 && !boxy && lower * 2 > hb) { sl1 += 20; nl1 = "A0-FF lowercase accented letters (Amiga / ISO-8859-1)"; }
    if (c1 == 0 && boxy) sl1 = 30;
    if (bad == 0 && seqs > 0) sl1 = 4;
    v.push_back({"latin1", sl1, nl1});
    if (euro > 0 && c1 == 0 && !boxy) v.push_back({"iso8859_15", sl1 + 5, "byte A4 present (Euro sign in Latin-9)"});
    else v.push_back({"iso8859_15", sl1 - 8 > 0 ? sl1 - 8 : 1, "like Latin-1 with Euro"});
    std::stable_sort(v.begin(), v.end(), guessLess);
    return v;
}

std::string charsetPreview(const std::string &data, const std::string &cs, size_t maxChars) {
    size_t take = std::min(data.size(), maxChars * 4 + 8);
    std::string r = convertCharset(data.substr(0, take), cs, "latin1");
    std::string o; o.reserve(maxChars);
    for (unsigned char c : r) {
        if (o.size() >= maxChars) break;
        if (c < 0x20 && c != '\n' && c != '\r' && c != '\t') o += '?';
        else if (c >= 0x7F && c < 0xA0) o += '?';
        else o += (char)c;
    }
    return o;
}

int unrepresentableCount(const std::string &t, const std::string &cs0) {
    std::string cs = csNorm(cs0);
    if (cs == "utf8") return 0;
    bool bad[256]; bool built = false; int n = 0;
    for (unsigned char c : t) {
        if (c < 0x80) continue;
        if (!built) {
            for (int k = 0; k < 256; k++) {
                std::string one(1, (char)k);
                if (cs == "latin1") bad[k] = k >= 0x80 && k < 0xA0;
                else bad[k] = convertCharset(one, "latin1", cs) == "?";
            }
            built = true;
        }
        if (bad[c]) n++;
    }
    return n;
}

static bool isOle(const std::string &d) { return d.size() >= 8 && memcmp(d.data(), "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8) == 0; }
std::string importAs(const std::string &fmt0, const std::string &data0) {
    std::string fmt = fmt0, data = data0, t;
    if (fmt == "doc") {   // route by content: real Word binary, RTF saved as .doc, or plain text
        if (isOle(data)) { bool ok = false; t = wordDocToText(data, &ok); return normalizeEol(t); }
        size_t k = 0; while (k < data.size() && k < 8 && (data[k] == ' ' || data[k] == '\n' || data[k] == '\r')) k++;
        if (data.compare(k, 5, "{\\rtf") == 0) fmt = "rtf";
        else fmt = looksUtf8(data) ? "utf8" : "win1252";
    }
    if (fmt == "rtf") t = impRtf(data);
    else if (fmt == "html") t = impHtml(data);
    else if (fmt == "md") t = impMd(data);
    else if (fmt == "ftxt") t = impFtxt(data);
    else if (fmt == "ws") t = impWs(data);
    else if (fmt == "utf8" || fmt == "cp437" || fmt == "atarist" || fmt == "win1252" || fmt == "cp850" || fmt == "iso8859_15") t = convertCharset(data, fmt, "latin1");
    else t = data;
    if (fmt == "rtf" || fmt == "html" || fmt == "md") { std::string tt = convertCharset(t, "latin1", "latin1"); return normalizeEol(tt); }
    return normalizeEol(t);
}
std::string detectFormat(const std::string &path, const std::string &d) {
    std::string ext; size_t dot = path.rfind('.');
    if (dot != std::string::npos) for (size_t i = dot + 1; i < path.size(); i++) ext += (char)tolower((unsigned char)path[i]);
    if (isOle(d)) return "doc";
    if (d.compare(0, 5, "{\\rtf") == 0) return "rtf";
    if (d.size() > 12 && d.compare(0, 4, "FORM") == 0 && d.compare(8, 4, "FTXT") == 0) return "ftxt";
    if (ext == "doc") return "doc";
    if (ext == "rtf") return "rtf";
    if (ext == "html" || ext == "htm") return "html";
    if (ext == "md" || ext == "markdown") return "md";
    if (ext == "ws" || ext == "wsd") return "ws";
    if (looksUtf8(d)) return "utf8";
    return "txt";   // .txt / .asc / unknown
}

} // namespace pt
