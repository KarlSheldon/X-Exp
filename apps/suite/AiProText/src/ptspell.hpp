// AiProText - spelling, auto-correct, glossary, thesaurus. MIT licence.
#pragma once
#include <string>
#include <vector>
#include <set>
#include <map>

namespace pt {

class Speller {
public:
    bool loadFile(const std::string& path);          // one word per line
    bool loadDefault();                              // search standard locations
    void addWord(const std::string& w);              // adds (lower-cased)
    void ignore(const std::string& w) { ign_.insert(lower(w)); }
    bool check(const std::string& w) const;          // case-insensitive
    std::vector<std::string> suggest(const std::string& w, size_t max = 8) const;
    std::vector<std::string> match(const std::string& pattern, size_t max = 50) const; // ? and *
    size_t size() const { return words_.size(); }
    bool saveUser(const std::string& path) const;
    void loadUser(const std::string& path);
    static std::string lower(const std::string& s);
private:
    std::set<std::string> words_, ign_, user_;
};

class AutoCorrect {
public:
    bool loadFile(const std::string& path);          // "wrong right" per line
    void add(const std::string& a, const std::string& b) { map_[Speller::lower(a)] = b; }
    // Replacement preserving capitalisation (teh->the, Teh->The, TEH->THE).
    bool lookup(const std::string& word, std::string& out) const;
    // Fix "THe" -> "The"
    static bool fixTwoCaps(const std::string& word, std::string& out);
    size_t size() const { return map_.size(); }
private:
    std::map<std::string, std::string> map_;
};

class Glossary {
public:
    bool loadFile(const std::string& path);          // "abbr expansion" ; \n allowed
    void add(const std::string& a, const std::string& b) { map_[a] = b; }
    bool lookup(const std::string& abbr, std::string& out) const;
    size_t size() const { return map_.size(); }
private:
    std::map<std::string, std::string> map_;
};

class Thesaurus {
public:
    Thesaurus();                                     // built-in mini list
    bool loadFile(const std::string& path);          // "head:syn,syn,..."
    std::vector<std::string> lookup(const std::string& w) const;
private:
    std::map<std::string, std::vector<std::string>> map_;
};

} // namespace pt
