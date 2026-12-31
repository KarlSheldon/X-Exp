// AiProText layout / print engine: ProText stored commands (">TM 1\"") -> pages -> PostScript / PDF / text.
#pragma once
#include <string>
#include <vector>

namespace pt {

struct PrintSettings {
    double pageW = 8.27, pageH = 11.69;      // inches (A4)
    double tm = 1.0, bm = 1.0, sm = 1.0, em = -1, om = -1;   // margins (em/om default to sm)
    double hm = 0.5, fm = 0.5;               // header / footer margins
    int fontPt = 11;
    double lineSpacing = 1.0;                // LS
    bool landscape = false, justify = false, continuous = false, proportional = false;
    bool evenOnly = false, oddOnly = false, roman = false, blankSuppress = false;
    bool widowOrphan = true, formatWhilePrint = false;
    int columns = 1, copies = 1, startPage = 1, endPage = 0, pageStart = 1;
    std::string header, footer, evenHeader, oddHeader, evenFooter, oddFooter;
    std::string printerDriver = "PostScript";
    std::string jobTitle = "AiProText";
    int fontFamily = 0;       // FF_COURIER / FF_HELVETICA / FF_TIMES (see ptfont.hpp). Whole document uses this family; fontPt is the size.
    int paperPreset = 0;   // 0 A4, 1 Letter, 2 Legal, 3 A5
};

struct PLine { std::string text; bool centre = false; };
struct Page { std::vector<std::string> lines; std::vector<double> lh; std::vector<std::string> notes; int number = 1; std::string header, footer; double lm = 1.0; };
struct Layout {
    std::vector<Page> pages;
    int cpl = 80, rows = 60;       // characters per line, text rows per page
    double charW = 6.6, lineH = 13.2;
    PrintSettings eff;             // settings as modified by in-text commands
    std::vector<std::string> messages;   // DM / ST / WT notes met while laying out
};

typedef std::string (*FileInclude)(const std::string &path);
void setIncludeHook(FileInclude fn);

void applyPaper(PrintSettings &ps, int preset);
double parseSize(const std::string &s, double defUnitInches = 0.1);
std::string pageNumberText(int n, bool roman);
std::string toRoman(int n, bool lower);
Layout layoutDocument(const std::string &text, const PrintSettings &ps);
std::string renderPS(const Layout &L, const PrintSettings &ps);
std::string renderPDF(const Layout &L, const PrintSettings &ps);
std::string renderPlain(const Layout &L, const PrintSettings &ps);   // paginated text with form feeds
std::vector<int> pagesToPrint(const Layout &L, const PrintSettings &ps);
std::string mergeExpand(const std::string &text, std::vector<std::string> *msgs);   // mail-merge program (SV/DF/RU/IF/RP...)
// Text fragment placed at an absolute x (points from the left margin origin `lm`) so centred / justified / columnar text keeps its grid position.
// Runs of two or more spaces (and leading spaces) become gaps; each fragment is set proportionally in the chosen family.
struct TextFrag { double x = 0; std::string text; bool b = false, i = false, u = false; };
std::vector<TextFrag> fragmentLine(const std::string &line, const PrintSettings &ps, double charW);   // honours STY_* codes from ptconv.hpp (they toggle b/i/u and are not printed)
std::string stripPrintCommands(const std::string &text);              // remove > and < lines (for conversion)

} // namespace pt
