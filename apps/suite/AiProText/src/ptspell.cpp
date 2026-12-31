// AiProText - spelling, auto-correct, glossary, thesaurus. MIT licence.
#include "ptspell.hpp"
#include <fstream>
#include <algorithm>
#include <cctype>

namespace pt {

static std::string trimEol(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    return s;
}

std::string Speller::lower(const std::string& s) {
    std::string r = s;
    for (auto& c : r) c = (char)std::tolower((unsigned char)c);
    return r;
}

bool Speller::loadFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::string l;
    while (std::getline(f, l)) { l = trimEol(l); if (!l.empty()) words_.insert(lower(l)); }
    return true;
}

bool Speller::loadDefault() {
    static const char* paths[] = {
        "/sys/Apps/AiProText/support/Dictionaries/English_UK.dict",
        "/sys/Apps/AiWriter/support/Dictionaries/English_UK.dict",
        "/sys/Apps/AiProText/support/Dictionaries/words.txt",
        "support/Dictionaries/English_UK.dict",
        "../AiWriter/support/Dictionaries/English_UK.dict",
        "../../AiWriter/support/Dictionaries/English_UK.dict",
        "/usr/share/dict/words", nullptr };
    for (int i = 0; paths[i]; i++) if (loadFile(paths[i])) return true;
    return false;
}

void Speller::addWord(const std::string& w) { if (!w.empty()) { words_.insert(lower(w)); user_.insert(lower(w)); } }

bool Speller::check(const std::string& w) const {
    if (w.empty()) return true;
    bool alpha = false;
    for (unsigned char c : w) if (std::isalpha(c)) alpha = true;
    if (!alpha) return true;                         // numbers etc.
    std::string l = lower(w);
    if (words_.count(l) || ign_.count(l)) return true;
    // strip trailing 's possessive
    if (l.size() > 2 && l.compare(l.size() - 2, 2, "'s") == 0 && words_.count(l.substr(0, l.size() - 2))) return true;
    return false;
}

std::vector<std::string> Speller::suggest(const std::string& w, size_t max) const {
    std::vector<std::string> out;
    std::string l = lower(w);
    static const char* al = "abcdefghijklmnopqrstuvwxyz";
    std::set<std::string> seen;
    auto tryw = [&](const std::string& c) {
        if (!c.empty() && words_.count(c) && seen.insert(c).second) out.push_back(c);
    };
    // distance 1: delete, transpose, replace, insert
    for (size_t i = 0; i < l.size(); i++) { std::string c = l; c.erase(i, 1); tryw(c); }
    for (size_t i = 0; i + 1 < l.size(); i++) { std::string c = l; std::swap(c[i], c[i + 1]); tryw(c); }
    for (size_t i = 0; i < l.size(); i++)
        for (const char* a = al; *a; a++) { std::string c = l; c[i] = *a; tryw(c); }
    for (size_t i = 0; i <= l.size(); i++)
        for (const char* a = al; *a; a++) { std::string c = l; c.insert(i, 1, *a); tryw(c); }
    // distance 2 via limited scan of similar-length words sharing first letter
    if (out.size() < max && l.size() > 2) {
        for (auto it = words_.lower_bound(l.substr(0, 1)); it != words_.end() && (*it)[0] == l[0]; ++it) {
            const std::string& c = *it;
            if (c.size() + 2 < l.size() || c.size() > l.size() + 2) continue;
            // quick Levenshtein <= 2
            size_t n = l.size(), m = c.size();
            std::vector<int> prev(m + 1), cur(m + 1);
            for (size_t j = 0; j <= m; j++) prev[j] = (int)j;
            int rowmin = 0;
            for (size_t i = 1; i <= n; i++) {
                cur[0] = (int)i; rowmin = cur[0];
                for (size_t j = 1; j <= m; j++) {
                    int cost = l[i - 1] == c[j - 1] ? 0 : 1;
                    cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
                    rowmin = std::min(rowmin, cur[j]);
                }
                if (rowmin > 2) break;
                prev.swap(cur);
            }
            if (rowmin <= 2 && prev[m] <= 2 && seen.insert(c).second) out.push_back(c);
            if (out.size() >= max * 2) break;
        }
    }
    if (out.size() > max) out.resize(max);
    // restore capitalisation
    if (!w.empty() && std::isupper((unsigned char)w[0]))
        for (auto& s : out) s[0] = (char)std::toupper((unsigned char)s[0]);
    return out;
}

static bool globMatch(const char* p, const char* s) {
    if (!*p) return !*s;
    if (*p == '*') return globMatch(p + 1, s) || (*s && globMatch(p, s + 1));
    if (*s && (*p == '?' || *p == *s)) return globMatch(p + 1, s + 1);
    return false;
}

std::vector<std::string> Speller::match(const std::string& pattern, size_t max) const {
    std::vector<std::string> out;
    std::string p = lower(pattern);
    for (auto& w : words_) { if (globMatch(p.c_str(), w.c_str())) { out.push_back(w); if (out.size() >= max) break; } }
    return out;
}

bool Speller::saveUser(const std::string& path) const {
    std::ofstream f(path);
    if (!f) return false;
    for (auto& w : user_) f << w << "\n";
    return true;
}
void Speller::loadUser(const std::string& path) {
    std::ifstream f(path); std::string l;
    while (f && std::getline(f, l)) { l = trimEol(l); if (!l.empty()) { words_.insert(lower(l)); user_.insert(lower(l)); } }
}

// ---- AutoCorrect ----
bool AutoCorrect::loadFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::string l;
    while (std::getline(f, l)) {
        l = trimEol(l);
        if (l.empty() || l[0] == '#') continue;
        size_t sp = l.find(' ');
        if (sp == std::string::npos) continue;
        std::string r = l.substr(sp + 1);
        while (!r.empty() && r[0] == ' ') r.erase(0, 1);
        add(l.substr(0, sp), r);
    }
    return true;
}

bool AutoCorrect::lookup(const std::string& word, std::string& out) const {
    auto it = map_.find(Speller::lower(word));
    if (it == map_.end()) return false;
    out = it->second;
    if (word.size() > 1 && std::isupper((unsigned char)word[0]) && std::isupper((unsigned char)word[1])) {
        for (auto& c : out) c = (char)std::toupper((unsigned char)c);
    } else if (!word.empty() && std::isupper((unsigned char)word[0]) && !out.empty()) {
        out[0] = (char)std::toupper((unsigned char)out[0]);
    }
    return true;
}

bool AutoCorrect::fixTwoCaps(const std::string& w, std::string& out) {
    if (w.size() < 3) return false;
    if (!(std::isupper((unsigned char)w[0]) && std::isupper((unsigned char)w[1]))) return false;
    for (size_t i = 2; i < w.size(); i++) if (!std::islower((unsigned char)w[i])) return false;
    out = w; out[1] = (char)std::tolower((unsigned char)out[1]);
    return true;
}

// ---- Glossary ----
bool Glossary::loadFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::string l;
    while (std::getline(f, l)) {
        l = trimEol(l);
        if (l.empty() || l[0] == '#') continue;
        size_t sp = l.find(' ');
        if (sp == std::string::npos) continue;
        std::string r = l.substr(sp + 1), x;
        for (size_t i = 0; i < r.size(); i++) {
            if (r[i] == '\\' && i + 1 < r.size() && r[i + 1] == 'n') { x += '\n'; i++; } else x += r[i];
        }
        map_[l.substr(0, sp)] = x;
    }
    return true;
}
bool Glossary::lookup(const std::string& a, std::string& out) const {
    auto it = map_.find(a);
    if (it == map_.end()) return false;
    out = it->second; return true;
}

// ---- Thesaurus ----
Thesaurus::Thesaurus() {
    static const char* b[] = {
        "big:large,huge,vast,great,enormous", "small:little,tiny,minor,slight,compact",
        "good:fine,excellent,sound,decent,superior", "bad:poor,awful,faulty,inferior,dreadful",
        "fast:quick,rapid,swift,speedy,brisk", "slow:gradual,sluggish,leisurely,unhurried",
        "happy:glad,cheerful,content,joyful,pleased", "sad:unhappy,gloomy,sorrowful,downcast",
        "begin:start,commence,open,initiate", "end:finish,conclude,close,terminate,stop",
        "say:state,declare,remark,utter,mention", "make:create,build,produce,form,construct",
        "show:display,present,reveal,exhibit,demonstrate", "help:aid,assist,support,serve",
        "use:employ,utilise,apply,exploit", "get:obtain,acquire,receive,gain,fetch",
        "important:significant,vital,key,crucial,essential", "easy:simple,effortless,plain,straightforward",
        "hard:difficult,tough,arduous,demanding", "text:copy,prose,words,content,body",
        "write:compose,draft,author,record,pen", "edit:revise,amend,alter,modify,correct",
        "letter:note,message,missive,epistle", "page:sheet,leaf,folio", "change:alter,modify,vary,convert,adjust",
        "keep:retain,hold,preserve,maintain", "need:require,want,demand,lack", nullptr };
    for (int i = 0; b[i]; i++) {
        std::string l = b[i]; size_t c = l.find(':');
        std::vector<std::string> v; std::string cur;
        for (size_t k = c + 1; k <= l.size(); k++) { if (k == l.size() || l[k] == ',') { if (!cur.empty()) v.push_back(cur); cur.clear(); } else cur += l[k]; }
        map_[l.substr(0, c)] = v;
    }
}
bool Thesaurus::loadFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::string l;
    while (std::getline(f, l)) {
        l = trimEol(l);
        size_t c = l.find(':');
        if (c == std::string::npos) continue;
        std::vector<std::string> v; std::string cur;
        for (size_t k = c + 1; k <= l.size(); k++) { if (k == l.size() || l[k] == ',') { if (!cur.empty()) v.push_back(cur); cur.clear(); } else cur += l[k]; }
        map_[Speller::lower(l.substr(0, c))] = v;
    }
    return true;
}
std::vector<std::string> Thesaurus::lookup(const std::string& w) const {
    std::string l = Speller::lower(w);
    auto it = map_.find(l);
    if (it != map_.end()) return it->second;
    // reverse lookup: words listing w as a synonym
    std::vector<std::string> out;
    for (auto& kv : map_) for (auto& s : kv.second) if (s == l) { out.push_back(kv.first); break; }
    return out;
}

} // namespace pt
