// AiProText text conversion: import / export formats and character sets.
#pragma once
#include <string>
#include <vector>

namespace pt {

// Style control codes embedded in document text (shown WYSIWYG, converted on export).
constexpr char STY_BOLD = 0x1c, STY_ITALIC = 0x1d, STY_UNDER = 0x1e;

struct FormatInfo { const char *id; const char *label; const char *ext; bool canImport, canExport; };
const std::vector<FormatInfo> &formats();

// fmt: txt latin1 utf8 cp437 atarist ascii rtf html md ftxt ws
std::string exportAs(const std::string &fmt, const std::string &text, const std::string &title, int flags);
std::string importAs(const std::string &fmt, const std::string &data);
std::string detectFormat(const std::string &path, const std::string &data);

// Character sets: latin1 utf8 cp437 atarist win1252 ascii
std::string convertCharset(const std::string &s, const std::string &from, const std::string &to);
std::string normalizeEol(const std::string &s);                       // CR/CRLF/LF -> LF
std::string applyEol(const std::string &s, const std::string &eol);   // LF -> eol
std::string detectEol(const std::string &s);
bool looksUtf8(const std::string &s);

// ---- additions: Word .doc, code-page detection / selection ----
// Formats added to formats(): "doc" (import: Word 97-2003 binary text extraction or RTF-named-.doc or plain text; export: RTF written as .doc, opens in Word),
//   "asc" (plain ASCII, .asc), "win1252" (ANSI), "iso8859_15".  detectFormat() must recognise OLE2 (D0 CF 11 E0) as "doc", "{\\rtf" as "rtf", .asc/.txt as txt.
std::string wordDocToText(const std::string &data, bool *ok = nullptr);   // extract text from a Word 97-2003 .doc (OLE2). Never crashes on bad input.

struct CharsetInfo { const char *id; const char *label; };
const std::vector<CharsetInfo> &charsets();    // ordered for menus: ascii (7-bit), win1252 (ANSI), latin1, iso8859_15, utf8, cp437, cp850, atarist ... (every id works with convertCharset)

struct CharsetGuess { std::string id; int score = 0; std::string note; };   // score 0..100
// Rank likely encodings of raw bytes (best first, at least 2 entries when data has high bytes; ["ascii"] when pure 7-bit).
std::vector<CharsetGuess> detectCharset(const std::string &data);
// Text decoded to internal Latin-1 for a preview, truncated to `maxChars`; characters not representable become '?'.
std::string charsetPreview(const std::string &data, const std::string &cs, size_t maxChars = 600);
// Number of characters that cannot be represented when saving internal Latin-1 text as `cs` (for the "lossy save" warning).
int unrepresentableCount(const std::string &latin1Text, const std::string &cs);

} // namespace pt
