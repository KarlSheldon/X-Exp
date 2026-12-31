// AiProText - syntax highlighting + auto indent. MIT licence.
// Definitions are .syn text (see docs/SyntaxDefinitions.md); built-ins are embedded copies of
// support/Syntax/*.syn and go through exactly the same parser.
#include "ptsyntax.hpp"
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <dirent.h>
#include <memory>
#include <string_view>

namespace pt {

namespace {
inline bool isWs(unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
inline bool isDig(unsigned char c) { return c >= '0' && c <= '9'; }
inline bool isAlpha(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80; }
inline bool isIdc(unsigned char c) { return isAlpha(c) || isDig(c); }
inline bool isHex(unsigned char c) { return isDig(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
inline unsigned char lc(unsigned char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
std::string lower(std::string s) { for (auto& c : s) c = (char)lc((unsigned char)c); return s; }

// sorted word table; words stored lowercase when the language is case-insensitive
struct WordSet {
    std::vector<std::pair<std::string, uint8_t>> w;
    void build(bool ci) {
        if (ci) for (auto& e : w) e.first = lower(e.first);
        std::stable_sort(w.begin(), w.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        w.erase(std::unique(w.begin(), w.end(), [](const auto& a, const auto& b) { return a.first == b.first; }), w.end());
    }
    static int cmp(std::string_view x, const std::string& s, bool ci) {
        size_t n = std::min(x.size(), s.size());
        for (size_t i = 0; i < n; ++i) {
            unsigned char a = ci ? lc((unsigned char)x[i]) : (unsigned char)x[i], b = (unsigned char)s[i];
            if (a != b) return a < b ? -1 : 1;
        }
        return x.size() == s.size() ? 0 : (x.size() < s.size() ? -1 : 1);
    }
    int find(std::string_view x, bool ci) const {     // kind or -1; no allocation
        size_t lo = 0, hi = w.size();
        while (lo < hi) {
            size_t m = (lo + hi) / 2; int c = cmp(x, w[m].first, ci);
            if (c == 0) return w[m].second;
            if (c < 0) hi = m; else lo = m + 1;
        }
        return -1;
    }
    bool has(std::string_view x, bool ci) const { return find(x, ci) >= 0; }
};

enum NumStyle { N_SIMPLE, N_C, N_PASCAL, N_BASIC };
}

struct SynLang {
    std::string id, name;
    std::vector<std::string> exts, files, lineComments;
    std::vector<std::pair<std::string, std::string>> blocks;
    bool ci = false, labelColon = false, labelLine = false;
    std::string strDelims, ops, suffix, preproc, indentChars;
    char esc = 0, varPrefix = 0;
    NumStyle num = N_SIMPLE;
    WordSet words, remWords, labelAfter, indLast, indFirst, indColon;
    std::vector<std::string> dedent;
};

namespace {
const char* const kBuiltins[] = {
R"SYN(# AiProText syntax definition: C
id c
name C
ext c h
case sensitive
comment //
block /* */
string " '
escape \
number c
preproc #
label colon
operators +-*/%=<>!&|^~?:.,;()[]{}
keywords auto break case const continue default do else enum extern for goto if inline
keywords register restrict return sizeof static struct switch typedef union volatile while
keywords NULL true false
types void char short int long float double signed unsigned bool size_t ssize_t FILE
types int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t intptr_t uintptr_t
types BYTE WORD LONG UBYTE UWORD ULONG APTR STRPTR BOOL
indent_chars {
indent_colon case default
dedent }
)SYN",
R"SYN(# AiProText syntax definition: C++
id cpp
name C++
ext cpp cc cxx c++ hpp hh hxx
case sensitive
comment //
block /* */
string " '
escape \
number c
preproc #
label colon
operators +-*/%=<>!&|^~?:.,;()[]{}
keywords alignas alignof and and_eq asm auto break case catch class compl concept const
keywords consteval constexpr constinit const_cast continue co_await co_return co_yield
keywords decltype default delete do dynamic_cast else enum explicit export extern false
keywords final for friend goto if inline mutable namespace new noexcept not not_eq nullptr
keywords operator or or_eq override private protected public register reinterpret_cast
keywords requires return sizeof static static_assert static_cast struct switch template
keywords this thread_local throw true try typedef typeid typename union using virtual
keywords volatile while xor xor_eq NULL
types void bool char char8_t char16_t char32_t wchar_t short int long float double signed
types unsigned size_t ssize_t string vector map set array unique_ptr shared_ptr
types int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t intptr_t uintptr_t
types BYTE WORD LONG UBYTE UWORD ULONG APTR STRPTR BOOL
indent_chars {
indent_colon case default public private protected
dedent }
)SYN",
R"SYN(# AiProText syntax definition: Pascal
id pascal
name Pascal
ext pas pp
case insensitive
comment //
block { }
block (* *)
string '
number pascal
operators +-*/=<>:.,;()[]^@
keywords and array as asm begin case class const constructor destructor div do downto
keywords else end except exports file finally for function goto if implementation in
keywords inherited inline interface label library mod nil not object of on or packed
keywords procedure program property raise record repeat set shl shr then threadvar to
keywords try type unit until uses var while with xor true false
types integer real boolean char string byte word longint shortint cardinal longword
types double single extended text pointer smallint int64 comp currency
functions write writeln read readln abs sqr sqrt sin cos arctan ln exp ord chr succ pred
functions odd round trunc inc dec new dispose length copy pos concat upcase assign reset
functions rewrite close eof eoln halt exit val str delete insert fillchar move
indent_last begin repeat then do else of try except finally record
dedent end until else except finally
)SYN",
R"SYN(# AiProText syntax definition: AmigaBASIC
id amigabasic
name Amiga BASIC
ext bas
case insensitive
comment '
comment_word REM
string "
number basic
ident_suffix $%&!#
label lineno
label colon
operators +-*/\^=<>,;()
keywords abs all and append as base beep break call chain chdir circle clear close cls
keywords collision color common cont data declare def defdbl defint deflng defsng defstr
keywords dim do else elseif end eqv erase error exit field files for function get gosub
keywords goto if imp input kill let library line list load locate loop lset menu merge
keywords mod mouse name new next not object off on open option or out paint palette
keywords pattern pcopy point poke pokel pokew preset print pset put randomize read
keywords restore resume return rmdir rset run save say screen scroll shared sleep sound
keywords static step stop sub swap system tab then to tron troff until using wave wend
keywords while width window write xor area areafill pos lpos lprint stick strig
types integer long single double string short
functions asc atn cdbl cint clng csng csrlin cos cvd cvi cvl cvs eof erl err exp fix fre
functions hex$ inkey$ input$ instr int lbound left$ len loc lof log mid$ mkd$ mki$ mkl$
functions mks$ oct$ peek peekl peekw right$ rnd sadd sgn sin space$ spc sqr str$ string$
functions tan time$ timer date$ translate$ ubound ucase$ val varptr
indent_first for while sub do
indent_last then else
dedent next wend end else elseif loop
)SYN",
R"SYN(# AiProText syntax definition: ARexx
id arexx
name ARexx
ext rexx rx
case insensitive
block /* */
string ' "
number simple
label colon
operators +-*/%=<>|&\,()
keywords address arg break by call do drop else end exit expose for forever if interpret
keywords iterate leave nop numeric options otherwise parse procedure pull push queue
keywords return say select signal then to until upper var value when while with off on
keywords error halt syntax novalue failure external digits form fuzz scientific
keywords engineering version source over
functions abbrev abs address arg b2c bitand bitchg bitclr bitcomp bitor bitset bittst
functions bitxor c2b c2d c2x center close closeport compare compress copies d2c d2x
functions datatype date delstr delword errortext eof exists export find forms format
functions freespace getarg getclip getpkt getspace hash import index insert lastpos left
functions length max min offset open openport overlay pos pragma random randu readch
functions readln reply reverse right seek setclip show sign sourceline space storage
functions strip substr subword symbol time trace translate trim trunc typepkt verify
functions waitpkt word wordindex wordlength wordpos words write writech writeln xrange
functions x2b x2c x2d
indent_first do select otherwise
indent_last do then else select otherwise
dedent end else
)SYN",
R"SYN(# AiProText syntax definition: AmigaDOS shell script
id amigashell
name AmigaDOS Script
ext script cmd
file startup-sequence user-startup shell-startup s-startup
case insensitive
comment ;
string "
escape *
number simple
variable $
label_after lab skip
operators <>|
keywords if else endif skip endskip lab quit not warn error fail val eq gt ge exists
keywords endcli
functions echo ask which failat run alias assign copy delete dir list path set setenv
functions getenv unset unsetenv cd makedir rename type more join protect resident stack
functions wait newcli execute fault version avail info date mount search sort status
functions prompt ed addbuffers binddrivers loadwb setpatch
indent_first if else skip
dedent endif else endskip
)SYN",
};

std::vector<std::string> splitWs(const std::string& s) {
    std::vector<std::string> r; size_t i = 0, n = s.size();
    while (i < n) {
        while (i < n && isWs((unsigned char)s[i])) ++i;
        size_t j = i; while (j < n && !isWs((unsigned char)s[j])) ++j;
        if (j > i) r.push_back(s.substr(i, j - i));
        i = j;
    }
    return r;
}

SynLang* parseSyn(const std::string& text, std::string* err) {
    auto fail = [&](size_t ln, const std::string& m) -> SynLang* {
        if (err) *err = "line " + std::to_string(ln) + ": " + m;
        return nullptr;
    };
    if (text.size() > (1u << 20)) return fail(0, "file too large");
    if (text.find('\0') != std::string::npos) return fail(0, "binary data");
    std::unique_ptr<SynLang> L(new SynLang);
    std::vector<std::string> kw, ty, fn, rem, lblA, indL, indF, indC;
    bool sawId = false;
    size_t pos = 0, ln = 0;
    while (pos <= text.size()) {
        size_t e = text.find('\n', pos); if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos); pos = e + 1; ++ln;
        if (line.size() > 4096) return fail(ln, "line too long");
        auto t = splitWs(line);
        if (t.empty() || t[0][0] == '#') continue;
        std::string k = lower(t[0]);
        for (auto& c : k) if (c == '-') c = '_';
        std::vector<std::string> a(t.begin() + 1, t.end());
        auto cat = [&]() { std::string s; for (auto& x : a) s += x; return s; };
        auto need = [&](size_t n) { return a.size() >= n; };
        auto app = [&](std::vector<std::string>& v) { v.insert(v.end(), a.begin(), a.end()); };
        if (!need(1)) return fail(ln, "missing value for '" + k + "'");
        for (auto& x : a) if (x.size() > 64 && k != "string" && k != "operators") return fail(ln, "word too long");
        if (k == "id") {
            std::string id = lower(a[0]);
            for (unsigned char c : id) if (!isIdc(c) && c != '-' && c != '+') return fail(ln, "bad id");
            if (id.size() > 32 || a.size() != 1) return fail(ln, "bad id");
            L->id = id; sawId = true;
        } else if (k == "name") {
            size_t p = line.find(t[0]) + t[0].size();
            while (p < line.size() && isWs((unsigned char)line[p])) ++p;
            size_t q = line.size(); while (q > p && isWs((unsigned char)line[q - 1])) --q;
            L->name = line.substr(p, q - p);
        } else if (k == "ext") { for (auto x : a) { if (x[0] == '.') x.erase(0, 1); L->exts.push_back(lower(x)); } }
        else if (k == "file") { for (auto& x : a) L->files.push_back(lower(x)); }
        else if (k == "case") {
            std::string v = lower(a[0]);
            if (v == "sensitive") L->ci = false; else if (v == "insensitive") L->ci = true; else return fail(ln, "case must be sensitive|insensitive");
        } else if (k == "comment") L->lineComments.push_back(a[0]);
        else if (k == "comment_word") app(rem);
        else if (k == "block") { if (a.size() != 2) return fail(ln, "block needs start and end"); L->blocks.emplace_back(a[0], a[1]); }
        else if (k == "string") L->strDelims += cat();
        else if (k == "escape") L->esc = lower(a[0]) == "none" ? 0 : a[0][0];
        else if (k == "number") {
            std::string v = lower(a[0]);
            if (v == "c") L->num = N_C; else if (v == "pascal") L->num = N_PASCAL; else if (v == "basic") L->num = N_BASIC;
            else if (v == "simple") L->num = N_SIMPLE; else return fail(ln, "number must be c|pascal|basic|simple");
        } else if (k == "preproc") L->preproc = a[0];
        else if (k == "label") {
            std::string v = lower(a[0]);
            if (v == "colon") L->labelColon = true; else if (v == "lineno") L->labelLine = true; else return fail(ln, "label must be colon|lineno");
        } else if (k == "label_after") app(lblA);
        else if (k == "variable") L->varPrefix = a[0][0];
        else if (k == "operators") L->ops += cat();
        else if (k == "ident_suffix") L->suffix += cat();
        else if (k == "keywords") app(kw);
        else if (k == "types") app(ty);
        else if (k == "functions") app(fn);
        else if (k == "indent_chars") L->indentChars += cat();
        else if (k == "indent_last") app(indL);
        else if (k == "indent_first") app(indF);
        else if (k == "indent_colon") app(indC);
        else if (k == "dedent") { for (auto& x : a) L->dedent.push_back(L->ci ? lower(x) : x); }
        else return fail(ln, "unknown directive '" + t[0] + "'");
    }
    if (!sawId) return fail(0, "missing id");
    if (L->name.empty()) L->name = L->id;
    // 'case' may come after the lists, so lowercase dedent words here
    if (L->ci) for (auto& x : L->dedent) x = lower(x);
    auto fill = [&](WordSet& s, const std::vector<std::string>& v, uint8_t kind) { for (auto& x : v) s.w.emplace_back(x, kind); };
    fill(L->words, kw, T_KEYWORD); fill(L->words, ty, T_TYPE); fill(L->words, fn, T_FUNC);
    fill(L->remWords, rem, 1); fill(L->labelAfter, lblA, 1);
    fill(L->indLast, indL, 1); fill(L->indFirst, indF, 1); fill(L->indColon, indC, 1);
    for (WordSet* s : {&L->words, &L->remWords, &L->labelAfter, &L->indLast, &L->indFirst, &L->indColon}) s->build(L->ci);
    return L.release();
}

inline bool match(const char* s, size_t n, size_t i, const std::string& m) {
    return !m.empty() && i + m.size() <= n && memcmp(s + i, m.data(), m.size()) == 0;
}

size_t scanNumber(const SynLang& L, const char* s, size_t n, size_t i) {
    size_t j = i;
    auto at = [&](size_t k) -> unsigned char { return k < n ? (unsigned char)s[k] : 0; };
    switch (L.num) {
    case N_SIMPLE: while (j < n && (isIdc((unsigned char)s[j]) || s[j] == '.')) ++j; return j;
    case N_PASCAL:
        if (s[j] == '$') { ++j; while (isHex(at(j))) ++j; return j; }
        break;
    case N_BASIC:
        if (s[j] == '&') { ++j; if (at(j) == 'h' || at(j) == 'H') { ++j; while (isHex(at(j))) ++j; } else { ++j; while (isDig(at(j))) ++j; }
            if (at(j) == '&') ++j;
            return j; }
        break;
    case N_C:
        if (s[j] == '0' && (lc(at(j + 1)) == 'x' || lc(at(j + 1)) == 'b')) { j += 2; while (isIdc(at(j))) ++j; return j; }
        break;
    }
    while (isDig(at(j))) ++j;
    if (at(j) == '.' && (L.num == N_C || isDig(at(j + 1)))) { ++j; while (isDig(at(j))) ++j; }
    unsigned char e = lc(at(j));
    if ((e == 'e' || (L.num == N_BASIC && e == 'd')) && (isDig(at(j + 1)) || ((at(j + 1) == '+' || at(j + 1) == '-') && isDig(at(j + 2))))) {
        j += 2; while (isDig(at(j))) ++j;
    }
    if (L.num == N_C) while (strchr("uUlLfF", at(j)) && at(j)) ++j;
    else if (L.num == N_BASIC) { if (at(j) && strchr("%&!#", at(j))) ++j; }
    return j;
}

const SynLang* findLang(const std::vector<SynLang*>& v, const std::string& id) {
    for (auto* l : v) if (l->id == id) return l;
    return nullptr;
}
} // namespace

SyntaxManager::SyntaxManager() {}
SyntaxManager::~SyntaxManager() { for (auto* l : langs_) delete l; }

static void addLang(std::vector<SynLang*>& v, SynLang* L) {
    for (auto*& x : v) if (x->id == L->id) { delete x; x = L; return; }
    v.push_back(L);
}

void SyntaxManager::loadBuiltins() {
    for (const char* t : kBuiltins) {
        SynLang* L = parseSyn(t, nullptr);
        if (!L) continue;
        if (findLang(langs_, L->id)) delete L; else langs_.push_back(L);   // never clobber a user override
    }
}

bool SyntaxManager::loadText(const std::string& text, std::string* err) {
    SynLang* L = parseSyn(text, err);
    if (!L) return false;
    addLang(langs_, L);
    return true;
}

int SyntaxManager::loadDir(const std::string& dir) {
    DIR* d = opendir(dir.c_str());
    if (!d) return 0;
    std::vector<std::string> names;
    while (dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n.size() > 4 && lower(n.substr(n.size() - 4)) == ".syn") names.push_back(n);
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    std::string base = dir;
    if (!base.empty() && base.back() != '/' && base.back() != ':') base += '/';
    int cnt = 0;
    for (auto& n : names) {
        FILE* f = fopen((base + n).c_str(), "rb");
        if (!f) continue;
        std::string txt; char buf[2048]; size_t r;
        while ((r = fread(buf, 1, sizeof buf, f)) > 0 && txt.size() <= (1u << 20)) txt.append(buf, r);
        fclose(f);
        if (loadText(txt, nullptr)) ++cnt;
    }
    return cnt;
}

std::vector<std::string> SyntaxManager::ids() const {
    std::vector<std::string> r; for (auto* l : langs_) r.push_back(l->id); return r;
}
std::string SyntaxManager::name(const std::string& id) const { auto* l = findLang(langs_, id); return l ? l->name : std::string(); }
bool SyntaxManager::known(const std::string& id) const { return findLang(langs_, id) != nullptr; }

std::string SyntaxManager::detectByFilename(const std::string& path) const {
    size_t p = path.find_last_of("/:");
    std::string b = lower(p == std::string::npos ? path : path.substr(p + 1));
    if (b.empty()) return "";
    size_t dot = b.rfind('.');
    std::string ext = dot == std::string::npos ? std::string() : b.substr(dot + 1);
    for (size_t i = langs_.size(); i-- > 0;)      // later (user-added) definitions win
        for (auto& f : langs_[i]->files) if (f == b) return langs_[i]->id;
    if (!ext.empty())
        for (size_t i = langs_.size(); i-- > 0;)
            for (auto& x : langs_[i]->exts) if (x == ext) return langs_[i]->id;
    return "";
}

void SyntaxManager::highlightLine(const std::string& id, const std::string& line, int& state, std::vector<uint8_t>& out) const {
    out.assign(line.size(), T_PLAIN);
    const SynLang* Lp = findLang(langs_, id);
    if (!Lp) return;
    const SynLang& L = *Lp;
    const char* s = line.data(); const size_t n = line.size();
    uint8_t* o = out.data();
    size_t i = 0;
    auto fill = [&](size_t a, size_t b, uint8_t k) { if (b > n) b = n; for (; a < b; ++a) o[a] = k; };
    if (state > 0 && (size_t)state <= L.blocks.size()) {
        const std::string& e = L.blocks[state - 1].second;
        size_t p = line.find(e);
        if (p == std::string::npos) { fill(0, n, T_COMMENT); return; }
        i = p + e.size(); fill(0, i, T_COMMENT);
    }
    state = 0;
    bool first = true, pp = false, lblNext = false;
    while (i < n) {
        unsigned char c = (unsigned char)s[i];
        if (isWs(c)) { ++i; continue; }
        const bool wasFirst = first; first = false;
        auto K = [&](uint8_t k) { return pp ? (uint8_t)T_PREPROC : k; };
        if (wasFirst && match(s, n, i, L.preproc)) pp = true;
        bool done = false;
        for (size_t b = 0; b < L.blocks.size() && !done; ++b) {
            const auto& bl = L.blocks[b];
            if (!match(s, n, i, bl.first)) continue;
            size_t st = i + bl.first.size();
            size_t e = line.find(bl.second, st);
            if (e == std::string::npos) { fill(i, n, T_COMMENT); state = (int)b + 1; return; }
            e += bl.second.size(); fill(i, e, T_COMMENT); i = e; done = true;
        }
        if (done) continue;
        for (auto& m : L.lineComments) if (match(s, n, i, m)) { fill(i, n, T_COMMENT); return; }
        if (L.strDelims.find((char)c) != std::string::npos) {
            size_t j = i + 1;
            while (j < n && s[j] != (char)c) { if (L.esc && s[j] == L.esc) ++j; ++j; }
            fill(i, j + 1, K(T_STRING)); i = j + 1; continue;
        }
        const bool numStart = isDig(c) || (c == '.' && i + 1 < n && isDig((unsigned char)s[i + 1])) ||
            (c == '$' && L.num == N_PASCAL && i + 1 < n && isHex((unsigned char)s[i + 1])) ||
            (c == '&' && L.num == N_BASIC && i + 1 < n && strchr("hHoO", s[i + 1]));
        if (L.varPrefix && c == (unsigned char)L.varPrefix && i + 1 < n && (isAlpha((unsigned char)s[i + 1]) || s[i + 1] == '{')) {
            size_t j = i + 1;
            if (s[j] == '{') { while (j < n && s[j] != '}') ++j; if (j < n) ++j; }
            else while (j < n && isIdc((unsigned char)s[j])) ++j;
            fill(i, j, K(T_FUNC)); i = j; continue;
        }
        if (numStart) {
            size_t j = scanNumber(L, s, n, i); if (j <= i) j = i + 1;
            fill(i, j, K(wasFirst && L.labelLine && isDig(c) ? T_LABEL : T_NUMBER)); i = j; continue;
        }
        if (isAlpha(c)) {
            size_t j = i + 1;
            while (j < n && isIdc((unsigned char)s[j])) ++j;
            size_t je = j;
            if (j < n && L.suffix.find(s[j]) != std::string::npos) ++je;
            std::string_view w(s + i, je - i);
            int k = L.words.find(w, L.ci);
            if (L.remWords.has(w, L.ci)) { fill(i, n, T_COMMENT); return; }
            uint8_t kind = T_PLAIN;
            if (lblNext) { kind = T_LABEL; lblNext = false; }
            else if (k >= 0) { kind = (uint8_t)k; if (L.labelAfter.has(w, L.ci)) lblNext = true; }
            else if (L.labelColon && wasFirst && je < n && s[je] == ':' && (je + 1 >= n || s[je + 1] != ':')) { kind = T_LABEL; ++je; }
            fill(i, je, K(kind)); i = je; continue;
        }
        o[i] = K(L.ops.find((char)c) != std::string::npos ? T_OPERATOR : T_PLAIN);
        ++i;
    }
}

namespace {
// Returns last significant byte index+1 (ignores trailing whitespace and comments); 0 if none.
size_t sigEnd(const std::vector<uint8_t>& k, const std::string& s) {
    size_t e = s.size();
    while (e > 0 && (isWs((unsigned char)s[e - 1]) || k[e - 1] == T_COMMENT)) --e;
    return e;
}
}

std::string SyntaxManager::autoIndent(const std::string& id, const std::string& prev, int tabWidth, bool useTabs) const {
    size_t w = 0; while (w < prev.size() && (prev[w] == ' ' || prev[w] == '\t')) ++w;
    std::string r = prev.substr(0, w);
    const SynLang* Lp = findLang(langs_, id);
    if (!Lp) return r;
    const SynLang& L = *Lp;
    std::vector<uint8_t> k; int st = 0;
    highlightLine(id, prev, st, k);
    size_t e = sigEnd(k, prev);
    if (e == 0) return r;
    bool more = false;
    unsigned char last = (unsigned char)prev[e - 1];
    if (k[e - 1] != T_STRING && !L.indentChars.empty() && L.indentChars.find((char)last) != std::string::npos) more = true;
    // last word
    size_t ws = e; while (ws > 0 && isIdc((unsigned char)prev[ws - 1])) --ws;
    if (!more && ws < e && L.indLast.has(std::string_view(prev.data() + ws, e - ws), L.ci)) more = true;
    // first word (after optional line number)
    size_t p = w;
    while (p < e && isDig((unsigned char)prev[p])) ++p;
    while (p < e && isWs((unsigned char)prev[p])) ++p;
    size_t q = p; while (q < e && isIdc((unsigned char)prev[q])) ++q;
    if (!more && q > p && k[p] != T_COMMENT) {
        std::string_view fw(prev.data() + p, q - p);
        if (L.indFirst.has(fw, L.ci)) more = true;
        else if (last == ':' && L.indColon.has(fw, L.ci)) more = true;
    }
    if (more) r += useTabs ? std::string(1, '\t') : std::string((size_t)(tabWidth > 0 ? tabWidth : 4), ' ');
    return r;
}

bool SyntaxManager::dedentLine(const std::string& id, const std::string& text) const {
    const SynLang* L = findLang(langs_, id);
    if (!L) return false;
    size_t a = 0, b = text.size();
    while (a < b && isWs((unsigned char)text[a])) ++a;
    while (b > a && isWs((unsigned char)text[b - 1])) --b;
    if (a == b) return false;
    for (auto& d : L->dedent) {
        if (d.size() > b - a) continue;
        bool ok = true;
        for (size_t i = 0; i < d.size() && ok; ++i) {
            unsigned char c = (unsigned char)text[a + i];
            if ((L->ci ? lc(c) : c) != (unsigned char)d[i]) ok = false;
        }
        if (!ok) continue;
        if (!isIdc((unsigned char)d.back()) || a + d.size() == b || !isIdc((unsigned char)text[a + d.size()])) return true;
    }
    return false;
}

std::string SyntaxManager::formatHelp() {
    return
"AiProText syntax definition (.syn) - one directive per line, '#' starts a comment line.\n"
"  id <id>                 unique lowercase id (required)\n"
"  name <text>             menu name\n"
"  ext <e> ...             file extensions;  file <name> ... : whole file names\n"
"  case sensitive|insensitive\n"
"  comment <marker>        line comment (repeatable);  comment_word <w>: e.g. REM\n"
"  block <start> <end>     block comment, may span lines (repeatable)\n"
"  string <chars>          string delimiters;  escape <char>|none\n"
"  number c|pascal|basic|simple\n"
"  preproc <prefix>        preprocessor line prefix;  variable <char>: $var\n"
"  label colon|lineno      name: / line-number labels;  label_after <w>...: word after LAB\n"
"  operators <chars>       ident_suffix <chars> (BASIC $ %)\n"
"  keywords|types|functions <word> ...   (repeatable)\n"
"  indent_chars <chars>    indent after line ending in char\n"
"  indent_last|indent_first|indent_colon <word> ...   indent after line ending/starting with word\n"
"  dedent <word> ...       lines starting with word are shifted left when typed\n"
"See docs/SyntaxDefinitions.md. Put files in SYS:Apps/AiProText/support/Syntax/.\n";
}

} // namespace pt
