// AiProText - source-code syntax highlighting + auto indent. MIT licence.
// Languages are described by small text definition files (*.syn); the built-in languages
// (c, cpp, pascal, amigabasic, arexx, amigashell) are embedded .syn text parsed by the same code,
// so users can add more by dropping a .syn file into SYS:Apps/AiProText/support/Syntax/.
#pragma once
#include <string>
#include <vector>
#include <cstdint>

namespace pt {

enum TokKind : uint8_t { T_PLAIN = 0, T_KEYWORD, T_TYPE, T_STRING, T_NUMBER, T_COMMENT, T_PREPROC, T_OPERATOR, T_FUNC, T_LABEL, T_KINDS };

struct SynLang;   // opaque, defined in ptsyntax.cpp

class SyntaxManager {
public:
    SyntaxManager();
    ~SyntaxManager();
    SyntaxManager(const SyntaxManager&) = delete;
    SyntaxManager& operator=(const SyntaxManager&) = delete;

    void loadBuiltins();                                   // idempotent
    int  loadDir(const std::string& dir);                  // load every *.syn in dir; returns number loaded (user files override built-ins with same id)
    bool loadText(const std::string& synText, std::string* err = nullptr);   // parse one definition (for tests / ARexx)

    std::vector<std::string> ids() const;                  // in menu order: built-ins first, then user-added
    std::string name(const std::string& id) const;         // display name, "" if unknown
    bool known(const std::string& id) const;
    std::string detectByFilename(const std::string& path) const;   // by extension (and well-known names such as "s-startup"), "" if none

    // Highlight one line. `state` is the carried multi-line state (0 = normal; non-zero = inside block comment / multi-line string).
    // On return `out.size() == line.size()` with a TokKind per byte and `state` updated for the next line.
    // Unknown/empty id => everything T_PLAIN, state untouched.
    void highlightLine(const std::string& id, const std::string& line, int& state, std::vector<uint8_t>& out) const;

    // Auto indent: whitespace to put at the start of a new line created after `prevLine`
    // (copies leading whitespace; adds one level (tabWidth spaces, or the tab char if useTabs) after a line ending in '{', ':' (C labels excluded) ,
    //  "then", "do", "begin", "repeat", "DO", etc. per language `indent_after` rules; Pascal/BASIC/ARexx keyword aware).
    std::string autoIndent(const std::string& id, const std::string& prevLine, int tabWidth, bool useTabs) const;
    // Optional dedent hint: true if a line whose trimmed text is `lineText` should be shifted one level left when typed (e.g. "}", "end", "END", "next").
    bool dedentLine(const std::string& id, const std::string& lineText) const;

    // Text describing the definition format (for the in-app help).
    static std::string formatHelp();
private:
    std::vector<SynLang*> langs_;
};

} // namespace pt
