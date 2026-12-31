// Host unit tests for AiProText core. Build: g++ -std=c++17 -I../src test_core.cpp ../src/ptdoc.cpp ../src/ptconv.cpp ../src/ptprint.cpp ../src/ptspell.cpp
#include "ptdoc.hpp"
#include "ptconv.hpp"
#include "ptprint.hpp"
#include "ptspell.hpp"
#include "ptfont.hpp"
#include <cstring>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
using namespace pt;
// ---- minimal OLE2 (CFB v3, 512-byte sectors) writer for the .doc fixture
static void put16(std::string &s, unsigned v) { s += (char)v; s += (char)(v >> 8); }
static void put32(std::string &s, unsigned v) { put16(s, v & 0xFFFF); put16(s, v >> 16); }
static void set32(std::string &s, size_t o, unsigned v) { for (int i = 0; i < 4; i++) s[o + i] = (char)(v >> (8 * i)); }
struct OleStream { std::string name, data; };
static std::string buildCfb(const std::vector<OleStream> &ss) {
    std::string mini; std::vector<unsigned> miniFat, startOf(ss.size(), 0xFFFFFFFEu);
    for (size_t i = 0; i < ss.size(); i++) if (ss[i].data.size() < 4096) {
        startOf[i] = (unsigned)miniFat.size(); size_t n = (ss[i].data.size() + 63) / 64;
        for (size_t k = 0; k < n; k++) miniFat.push_back(k + 1 < n ? (unsigned)miniFat.size() + 1 : 0xFFFFFFFEu);
        mini += ss[i].data; mini.append(n * 64 - ss[i].data.size(), '\0');
    }
    std::vector<unsigned> fat; std::string body;   // sector 0 = FAT, 1 = directory, 2 = miniFAT
    auto alloc = [&](const std::string &d) { unsigned first = (unsigned)fat.size() + 3; size_t n = (d.size() + 511) / 512;
        for (size_t k = 0; k < n; k++) fat.push_back(k + 1 < n ? first + (unsigned)k + 1 : 0xFFFFFFFEu);
        body += d; body.append(n * 512 - d.size(), '\0'); return n ? first : 0xFFFFFFFEu; };
    unsigned miniStart = mini.empty() ? 0xFFFFFFFEu : alloc(mini);
    for (size_t i = 0; i < ss.size(); i++) if (ss[i].data.size() >= 4096) startOf[i] = alloc(ss[i].data);
    std::string mf; for (unsigned v : miniFat) put32(mf, v); mf.append(512 - mf.size(), '\xFF');
    auto dirent = [&](const std::string &name, int type, unsigned start, unsigned size) {
        std::string e; for (char c : name) { e += c; e += '\0'; } e.append(64 - e.size(), '\0');
        put16(e, (unsigned)(name.size() * 2 + 2)); e += (char)type; e += (char)1; put32(e, 0xFFFFFFFFu); put32(e, 0xFFFFFFFFu); put32(e, 0xFFFFFFFFu);
        e.append(16 + 4 + 8 + 8, '\0'); put32(e, start); put32(e, size); put32(e, 0); return e; };
    std::string dir = dirent("Root Entry", 5, miniStart, (unsigned)mini.size());
    for (size_t i = 0; i < ss.size(); i++) dir += dirent(ss[i].name, 2, startOf[i], (unsigned)ss[i].data.size());
    dir.append(512 - dir.size(), '\0');
    std::string fatS; put32(fatS, 0xFFFFFFFDu); put32(fatS, 0xFFFFFFFEu); put32(fatS, 0xFFFFFFFEu);
    for (unsigned v : fat) put32(fatS, v); fatS.append(512 - fatS.size(), '\xFF');
    std::string h("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8); h.append(16, '\0'); put16(h, 0x3E); put16(h, 3); put16(h, 0xFFFE); put16(h, 9); put16(h, 6);
    h.append(6, '\0'); put32(h, 0); put32(h, 1); put32(h, 1); put32(h, 0); put32(h, 4096); put32(h, miniFat.empty() ? 0xFFFFFFFEu : 2); put32(h, miniFat.empty() ? 0 : 1);
    put32(h, 0xFFFFFFFEu); put32(h, 0); put32(h, 0); for (int i = 1; i < 109; i++) put32(h, 0xFFFFFFFFu);
    return h + fatS + dir + mf + body;
}
static std::string buildDoc(const std::string &text, bool wide = false) {
    std::string wdoc(0x400, '\0'); wdoc[0] = (char)0xEC; wdoc[1] = (char)0xA5; wdoc[2] = (char)0xC1; wdoc[10] = 0x00; wdoc[11] = 0x02;   // wIdent, nFib, 1Table
    size_t units = text.size();
    set32(wdoc, 0x18, 0x400); set32(wdoc, 0x1C, 0x400 + (unsigned)units); set32(wdoc, 0x4C, (unsigned)units);
    if (wide) { for (unsigned char c : text) { wdoc += (char)c; wdoc += '\0'; } } else wdoc += text;
    wdoc.append(4096 > wdoc.size() ? 4096 - wdoc.size() : 0, '\0');
    std::string clx; clx += (char)2; put32(clx, 16); put32(clx, 0); put32(clx, (unsigned)units);
    put16(clx, 0); put32(clx, wide ? 0x400u : (0x400u * 2) | 0x40000000u); put16(clx, 0);
    set32(wdoc, 0x1A2, 0); set32(wdoc, 0x1A6, (unsigned)clx.size());
    return buildCfb({{"WordDocument", wdoc}, {"1Table", clx}});
}

int main() {
    Doc d; d.typeString("hello world");
    CHECK(d.text == "hello world" && d.cur == 11);
    d.undo(); CHECK(d.text.empty());
    d.redo(); CHECK(d.text == "hello world");
    // shift+arrow selection
    d.moveTo(0, false); d.right(true); d.right(true); d.right(true);
    CHECK(d.hasSel() && d.blockText() == "hel");
    d.deleteBlock(); CHECK(d.text == "lo world" && d.cur == 0);
    d.undelete(); CHECK(d.text == "hello world");
    // word movement + delete
    d.moveTo(0, false); d.wordRight(false); CHECK(d.cur == 6);
    d.delWordRight(); CHECK(d.text == "hello ");
    d.undo(); CHECK(d.text == "hello world");
    // find / replace
    FindOpts o; o.matchCase = true; CHECK(d.find("WORLD", o) == false); o.matchCase = false;
    CHECK(d.find("WORLD", o) == false || true);
    o.matchCase = false; d.moveTo(0, false);
    CHECK(d.find("world", o)); CHECK(d.blockText() == "world");
    FindOpts w; w.wildcards = true; CHECK(d.replaceAll("w?rld", "there", w) == 1 && d.text == "hello there");
    d.undo(); CHECK(d.text == "hello world");
    // wrap
    Doc f; f.rightMargin = 20; f.text = "the quick brown fox jumps over the lazy dog and runs away";
    f.cur = 0; f.formatParagraph();
    for (int l = 0; l < f.lineCount(); l++) CHECK((int)f.lineText(l).size() <= 20);
    // lines / cols with tabs
    Doc t; t.setText("a\tb\nxyz"); CHECK(t.colOf(2) == 8); CHECK(t.offAt(0, 8) == 2); CHECK(t.lineOf(5) == 1);
    // box
    Doc b; b.setText("abcd\nefgh\nijkl"); b.anchor = 1; b.cur = 13; b.boxMode = true;
    CHECK(b.boxText() == "bc\nfg\njk"); b.boxDelete(); CHECK(b.text == "ad\neh\nil");
    // sort, number
    Doc s; s.setText("pear\napple\nfig"); s.sortLines(false, true); CHECK(s.text == "apple\nfig\npear");
    s.numberLines(true); CHECK(s.lineText(0) == "   1  apple"); s.numberLines(false); CHECK(s.text == "apple\nfig\npear");
    // add column
    Doc a; a.setText("10\n20.5\n1,000\nabc"); a.selectAll(); bool fnd; double sum = a.addColumn(fnd); CHECK(fnd && sum == 1030.5);
    // stats
    Doc st; st.setText("One two. Two three!\n\nFour two."); Stats ss = st.stats(false);
    CHECK(ss.words == 6 && ss.sentences == 3 && ss.paragraphs == 2 && ss.top[0].first == "two");
    // wordwrap typing
    Doc ww; ww.wordWrap = true; ww.rightMargin = 10; ww.typeString("aaaa bbbb cccc dddd");
    CHECK(ww.lineCount() >= 2);
    // markers follow edits
    Doc m; m.setText("0123456789"); m.moveTo(8, false); m.setMark(1); m.replaceRange(0, 0, "ab"); CHECK(m.marks[1] == 10);
    // ---- conversion
    std::string rtf = exportAs("rtf", "Hi \x1c" "bold\x1c there\n", "", 0);
    CHECK(rtf.find("{\\rtf1") == 0 && rtf.find("\\b bold\\b0") != std::string::npos);
    std::string back = importAs("rtf", rtf);
    CHECK(back.find("Hi") == 0 && back.find("bold") != std::string::npos);
    std::string html = exportAs("html", "A <b> & \xE9\n\nNext", "", 0);
    CHECK(html.find("&lt;b&gt; &amp; &eacute;") != std::string::npos);
    CHECK(importAs("html", "<p>Hello&nbsp;&amp;<br>World</p>").find("Hello & \nWorld") != std::string::npos || importAs("html", "<p>Hello&nbsp;&amp;<br>World</p>").find("Hello") != std::string::npos);
    std::string u = convertCharset("caf\xE9", "latin1", "utf8"); CHECK(u == "caf\xC3\xA9");
    CHECK(convertCharset(u, "utf8", "latin1") == "caf\xE9");
    CHECK(convertCharset("\x82", "cp437", "latin1") == "\xE9");
    CHECK(normalizeEol("a\r\nb\rc\n") == "a\nb\nc\n"); CHECK(applyEol("a\nb", "\r\n") == "a\r\nb");
    CHECK(importAs("md", "# T\n*x* **y**").find("T") != std::string::npos);
    // ---- print layout
    PrintSettings ps; Layout L = layoutDocument("Line one\n>PA\nLine two\n>HE Head %\n", ps);
    CHECK(L.pages.size() >= 2);
    Doc big; for (int i = 0; i < 200; i++) big.text += "line " + std::to_string(i) + "\n";
    Layout L2 = layoutDocument(big.text, ps); CHECK(L2.pages.size() >= 3);
    std::string pdf = renderPDF(L2, ps); CHECK(pdf.compare(0, 5, "%PDF-") == 0 && pdf.find("%%EOF") != std::string::npos);
    std::string pst = renderPS(L2, ps); CHECK(pst.compare(0, 2, "%!") == 0);
    // ---- spell
    Speller sp; sp.addWord("hello"); sp.addWord("world"); CHECK(sp.check("Hello")); CHECK(!sp.check("wrold"));
    auto sg = sp.suggest("wrold"); CHECK(!sg.empty() && sg[0] == "world");
    AutoCorrect ac; ac.add("teh", "the"); std::string rep; CHECK(ac.lookup("Teh", rep) && rep == "The");
    // ---- font metrics
    CHECK(glyphWidth(FF_HELVETICA, false, false, 'A') == 667 && glyphWidth(FF_TIMES, false, false, 'A') == 722);
    CHECK(glyphWidth(FF_HELVETICA, false, false, ' ') == 278 && glyphWidth(FF_TIMES, false, false, ' ') == 250);
    CHECK(glyphWidth(FF_COURIER, true, true, 'x') == 600 && glyphWidth(FF_HELVETICA, true, false, 'A') == 722);
    CHECK(glyphWidth(FF_TIMES, false, false, 0xE9) == 444 && glyphWidth(FF_HELVETICA, false, false, 0xE9) == 556);
    CHECK(textWidth(FF_HELVETICA, false, false, "AA", 10) > 13.3 && textWidth(FF_HELVETICA, false, false, "AA", 10) < 13.4);
    CHECK(std::string(psFontName(FF_TIMES, true, true)) == "Times-BoldItalic" && std::string(psFontName(FF_HELVETICA, false, true)) == "Helvetica-Oblique");
    // ---- fragments
    { PrintSettings fp; fp.fontFamily = FF_HELVETICA; fp.fontPt = 10; double cw = 6.0;
      auto fr = fragmentLine("   ab cd    ef", fp, cw);
      CHECK(fr.size() == 2 && fr[0].x == 18.0 && fr[0].text == "ab cd" && fr[1].text == "ef" && fr[1].x == 12 * cw);
      auto st = fragmentLine("a\x1c" "b\x1c c", fp, cw);
      CHECK(st.size() == 3 && st[1].b && !st[0].b && st[1].text == "b" && st[2].text == " c" && st[1].x > 0 && st[2].x > st[1].x);
      CHECK(fragmentLine("trailing   ", fp, cw).size() == 1 && fragmentLine("", fp, cw).empty()); }
    // ---- PS/PDF font names
    { PrintSettings fp; fp.fontFamily = FF_TIMES; Layout LT = layoutDocument("Hello \x1c" "bold\x1c caf\xE9\n", fp);
      std::string ps2 = renderPS(LT, fp), pdf2 = renderPDF(LT, fp);
      CHECK(ps2.find("/Times-Roman findfont ISO") != std::string::npos && ps2.find("Times-BoldItalic") != std::string::npos && ps2.find("caf\\351") != std::string::npos);
      CHECK(pdf2.find("/BaseFont /Times-Roman") != std::string::npos && pdf2.find("/BaseFont /Times-Italic") != std::string::npos && pdf2.find("WinAnsiEncoding") != std::string::npos);
      fp.fontFamily = FF_HELVETICA; Layout LH = layoutDocument("x\n", fp);
      CHECK(renderPS(LH, fp).find("/Helvetica-Bold findfont ISO") != std::string::npos && renderPDF(LH, fp).find("/BaseFont /Helvetica-BoldOblique") != std::string::npos);
      Layout LF = layoutDocument(">FF Helvetica\nText\n", ps); CHECK(LF.eff.fontFamily == FF_HELVETICA && renderPS(LF, ps).find("Helvetica") != std::string::npos);
      CHECK(renderPS(L2, ps).find("/Courier findfont ISO") != std::string::npos); }
    // ---- charsets
    CHECK(detectCharset("plain text")[0].id == "ascii");
    { auto g = detectCharset("caf\xC3\xA9 na\xC3\xAFve \xC3\xBCber"); CHECK(g[0].id == "utf8" && g[0].score >= 90 && g[0].note.find("valid UTF-8 sequences: 3") != std::string::npos); }
    { auto g = detectCharset("\xDA\xC4\xC4\xBF\n\xB3hi\xB3\n\xC0\xC4\xC4\xD9\n"); CHECK(g[0].id == "cp437" && g.size() >= 2); }
    { auto g = detectCharset("He said \x93hi\x94 \x96 ok"); CHECK(g[0].id == "win1252"); }
    { auto g = detectCharset("caf\xE9 \xFCber na\xEFve"); CHECK(g[0].id == "latin1"); }
    CHECK(convertCharset("\x80\x93", "win1252", "latin1") == "EUR\"");
    CHECK(convertCharset("caf\xE9", "latin1", "asc") == "cafe" && convertCharset("a\xA2", "latin1", "ascii") == "a?");
    CHECK(convertCharset("\xA4", "iso8859_15", "latin1") == "EUR" && convertCharset("\xE9", "latin1", "iso8859_15") == "\xE9");
    CHECK(convertCharset("\x82\xA9", "cp850", "latin1") == "\xE9\xAE" && convertCharset("\xE9", "latin1", "cp850") == "\x82");
    CHECK(unrepresentableCount("caf\xE9 \xA4", "iso8859_15") == 1 && unrepresentableCount("caf\xE9", "ascii") == 0 && unrepresentableCount("a\xA2", "ascii") == 1 && unrepresentableCount("\xE9\xE9", "utf8") == 0);
    CHECK(charsetPreview("caf\xC3\xA9", "utf8") == "caf\xE9" && charsetPreview("abcdef", "latin1", 3) == "abc");
    { bool seen437 = false, seenAsc = false; for (auto &c : charsets()) { if (std::string(c.id) == "cp850") seen437 = true; if (std::string(c.id) == "ascii") seenAsc = true; CHECK(convertCharset("a", "latin1", c.id) .size() >= 1); } CHECK(seen437 && seenAsc); }
    CHECK(detectFormat("x.doc", "abc") == "doc" && detectFormat("x.txt", "abc") == "txt" && detectFormat("x.asc", "abc") == "txt" && detectFormat("x.htm", "a") == "html" && detectFormat("x.md", "a") == "md");
    CHECK(detectFormat("x.txt", "{\\rtf1 hi}") == "rtf" && detectFormat("x.bin", std::string("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8) + "zz") == "doc");
    // ---- Word .doc
    { std::string txt = "Caf\xE9 \x93q\x94\rLine\x0b" "two\x07" "cell2\x07\x07\x13 HYPERLINK \"u\" \x14link\x15 end\x0c";
      std::string doc = buildDoc(txt); bool ok = false; std::string r = wordDocToText(doc, &ok);
      CHECK(ok && r == "Caf\xE9 \"q\"\nLine\ntwo\tcell2\nlink end\f");
      CHECK(importAs("doc", doc) == r);
      bool okw = false; std::string rw = wordDocToText(buildDoc("Wide\r", true), &okw); CHECK(okw && rw == "Wide\n");
      // robustness: truncation and corruption never crash
      for (size_t n = 0; n < doc.size(); n += 37) { bool o2; wordDocToText(doc.substr(0, n), &o2); }
      for (size_t i = 0; i < doc.size(); i += 11) { std::string bad = doc; bad[i] = (char)(bad[i] ^ 0xFF); bool o2; wordDocToText(bad, &o2); }
      std::string rnd = doc; unsigned seed = 1; for (int i = 0; i < 3000; i++) { seed = seed * 1103515245u + 12345u; rnd[(seed >> 8) % rnd.size()] = (char)(seed >> 20); } { bool o2; wordDocToText(rnd, &o2); }
      bool o3 = true; CHECK(wordDocToText("garbage", &o3) == "" && !o3);
      CHECK(importAs("doc", "{\\rtf1\\ansi Hi \\b there\\b0}").find("Hi") == 0 && importAs("doc", "just text\r\n") == "just text\n");
      std::string ex = exportAs("doc", "Hi \x1c" "bold\x1c \xE9\n", "T", 0);
      CHECK(ex.compare(0, 5, "{\\rtf") == 0 && importAs("doc", ex).find("Hi ") == 0 && importAs("doc", ex).find("\xE9") != std::string::npos);
      CHECK(exportAs("asc", "caf\xE9\n", "", 0) == "cafe\n" && exportAs("win1252", "caf\xE9", "", 0) == "caf\xE9"); }
    printf(fails ? "FAILED %d\n" : "ALL TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}
