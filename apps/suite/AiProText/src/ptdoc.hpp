// AiProText - ProText-style editor for AmI x64 (AmigaOS68k, MC68060).
// Core document model: platform independent so it can be unit-tested on the host.
// Inspired by Arnor's freeware Protext 6.x (manuals at aptanet.org); no Arnor code used.
#pragma once
#include <string>
#include <vector>
#include <map>

namespace pt {

struct FindOpts {
    bool matchCase = false;
    bool wholeWord = false;
    bool wildcards = false;   // ? = any char, * = any run inside a line
    bool ignoreSpace = false; // treat runs of white space as equal
    bool backwards = false;
};

struct Edit {
    int off = 0;
    std::string del, ins;
    int curBefore = 0, curAfter = 0;
    int grp = 0;
};

struct Stats {
    int chars = 0, words = 0, lines = 0, sentences = 0, paragraphs = 0;
    std::vector<std::pair<std::string, int>> top;   // most frequent words
};

class Doc {
public:
    std::string text;
    int cur = 0;
    int anchor = -1;            // selection anchor (-1 = none)
    int goalCol = -1;
    bool insertMode = true, dirty = false, boxMode = false;
    bool programMode = false, wordWrap = false, justify = false;
    bool autoIndent = true;
    int rightMargin = 76;       // formatting width in columns
    int tabWidth = 8;
    int marks[10];              // place markers
    int blkB = -1, blkE = -1;   // F9 style block markers
    std::string path, name;
    std::string lineEnding = "\n";   // as loaded: "\n", "\r\n" or "\r"
    std::string charset = "latin1";
    std::vector<Edit> undoStk, redoStk;
    std::vector<std::string> deleted;          // undelete stack (Ctrl-U)
    int prevPos = 0;            // "previous position" (Ctrl-L)

    Doc();
    void setText(const std::string &t);
    // ---- line index
    int lineCount() const;
    int lineStart(int n) const;
    int lineEnd(int n) const;      // offset of '\n' (or text.size())
    int lineOf(int off) const;
    int colOf(int off) const;      // column with tab expansion
    int offAt(int line, int col) const; // column (tab expanded) -> offset
    std::string lineText(int n) const;
    // ---- primitive edit
    void replaceRange(int off, int len, const std::string &s, bool newGroup = true);
    void beginGroup() { grpOpen = true; ++grpId; }
    void endGroup() { grpOpen = false; }
    bool undo();
    bool redo();
    // ---- typing / deleting
    void typeChar(unsigned char c);
    void typeString(const std::string &s);
    void newline();
    void backspace();
    void delChar();
    void delWordLeft(), delWordRight(), delToEol(), delToSol(), delLine();
    void delToSentenceEnd(), delToSentenceStart();
    void insertLine();
    void transpose();
    void splitLine();
    void joinLines();
    void caseChar(int mode);   // 0 toggle,1 upper,2 lower
    void caseWord(int mode);
    void undelete();
    // ---- movement (extend=true keeps selection with shift)
    void moveTo(int off, bool extend, bool keepGoal = false);
    void left(bool e), right(bool e), up(bool e), down(bool e);
    void wordLeft(bool e), wordRight(bool e);
    void home(bool e), end(bool e);
    void pageUp(int rows, bool e), pageDown(int rows, bool e);
    void docStart(bool e), docEnd(bool e);
    void sentenceStart(bool e), sentenceEnd(bool e);
    void paraPrev(bool e), paraNext(bool e);
    void gotoLine(int line1, bool e = false);
    void gotoColumn(int col1);
    void setMark(int n), gotoMark(int n);
    void gotoPrev();
    // ---- selection / blocks
    bool hasSel() const { return anchor >= 0 && anchor != cur; }
    int selB() const { return anchor < cur ? anchor : cur; }
    int selE() const { return anchor < cur ? cur : anchor; }
    void clearSel() { anchor = -1; }
    void selectAll();
    void selectWord();
    void selectLine();
    void toggleBlockMarker();        // F9
    void clearBlockMarkers();
    bool blockRange(int &b, int &e) const;   // selection first, then F9 markers
    std::string blockText() const;
    bool deleteBlock();
    void pasteText(const std::string &s);
    void moveBlockHere();
    void copyBlockHere();
    // box (column) mode
    std::string boxText() const;
    void boxDelete();
    // ---- search
    bool find(const std::string &pat, const FindOpts &o, bool fromCursor = true);
    int replaceAll(const std::string &pat, const std::string &rep, const FindOpts &o, bool selOnly = false);
    bool replaceCurrent(const std::string &rep);
    // ---- formatting
    void formatParagraph();
    void formatAll();
    void centreLine();
    void justifyParagraph();
    void alignLine(int how);   // 0 left, 1 centre, 2 right
    void indentBlock(int delta);
    // ---- tools
    Stats stats(bool blockOnly) const;
    void sortLines(bool descending, bool ignoreCase);
    void numberLines(bool add);
    void caseBlock(int mode);  // 1 upper 2 lower 3 title 0 toggle
    double addColumn(bool &found) const;   // sum numbers in block (or column under cursor)
    void stripTrailing();
    void expandTabs();
    int wordStartAt(int off) const;
    int wordEndAt(int off) const;
    std::string wordAt(int off) const;
    std::string pageMarkers() const;
    static bool isWordCh(unsigned char c);
private:
    mutable std::vector<int> ls;
    mutable bool idxOk = false;
    int grpId = 0; bool grpOpen = false;
    bool lastTyping = false; int lastTypeEnd = -1;
    void idx() const;
    void touch() { idxOk = false; dirty = true; }
    void saveDeleted(const std::string &s);
    bool matchAt(const std::string &t, int pos, const std::string &pat, const FindOpts &o, int &mlen) const;
    int findFrom(const std::string &pat, const FindOpts &o, int from, int &mlen) const;
    bool wordBoundary(int a, int b) const;
};

std::string toLower(std::string s);
std::string toUpper(std::string s);

} // namespace pt
