// Host tests for ptsyntax. g++ -std=c++17 -Wno-misleading-indentation -I../src test_syntax.cpp ../src/ptsyntax.cpp -o /tmp/pts && /tmp/pts
#include "ptsyntax.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sys/stat.h>
using namespace pt;

static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static SyntaxManager sm;
static std::vector<uint8_t> hl(const char* id, const std::string& l, int* st = nullptr) {
    std::vector<uint8_t> o; int s0 = 0; if (!st) st = &s0;
    sm.highlightLine(id, l, *st, o); return o;
}
// kind at the first occurrence of `sub` in line
static int kindAt(const char* id, const std::string& l, const std::string& sub, int occ = 0) {
    auto o = hl(id, l); size_t p = 0;
    for (int i = 0; i <= occ; ++i) { p = l.find(sub, i ? p + 1 : 0); if (p == std::string::npos) return -1; }
    return o[p];
}

int main() {
    sm.loadBuiltins(); sm.loadBuiltins();
    CHECK(sm.ids().size() == 6);
    const char* want[] = {"c", "cpp", "pascal", "amigabasic", "arexx", "amigashell"};
    for (int i = 0; i < 6; ++i) { CHECK(sm.ids()[i] == want[i]); CHECK(sm.known(want[i])); }
    CHECK(sm.name("amigabasic") == "Amiga BASIC");
    CHECK(sm.name("zzz").empty() && !sm.known("zzz"));

    // --- detectByFilename
    CHECK(sm.detectByFilename("foo.c") == "c");
    CHECK(sm.detectByFilename("DH0:Src/foo.H") == "c");
    for (const char* e : {"a.cpp", "a.cc", "a.cxx", "a.hpp"}) CHECK(sm.detectByFilename(e) == "cpp");
    CHECK(sm.detectByFilename("a.pas") == "pascal" && sm.detectByFilename("a.pp") == "pascal");
    CHECK(sm.detectByFilename("a.bas") == "amigabasic");
    CHECK(sm.detectByFilename("a.rexx") == "arexx" && sm.detectByFilename("a.rx") == "arexx");
    CHECK(sm.detectByFilename("a.script") == "amigashell" && sm.detectByFilename("a.cmd") == "amigashell");
    CHECK(sm.detectByFilename("S:Startup-Sequence") == "amigashell");
    CHECK(sm.detectByFilename("S:User-Startup") == "amigashell");
    CHECK(sm.detectByFilename("readme.txt").empty() && sm.detectByFilename("noext").empty() && sm.detectByFilename("").empty());

    // --- C
    std::string l = "int main(void) { return 0x1F + 3.5e-2f; } // hi";
    CHECK(kindAt("c", l, "int") == T_TYPE);
    CHECK(kindAt("c", l, "main") == T_PLAIN);
    CHECK(kindAt("c", l, "return") == T_KEYWORD);
    CHECK(kindAt("c", l, "0x1F") == T_NUMBER && kindAt("c", l, "F ") == T_NUMBER);
    CHECK(kindAt("c", l, "3.5e-2f") == T_NUMBER && kindAt("c", l, "f;") == T_NUMBER);
    CHECK(kindAt("c", l, "+") == T_OPERATOR);
    CHECK(kindAt("c", l, "// hi") == T_COMMENT && kindAt("c", l, "hi") == T_COMMENT);
    l = "#include <stdio.h> /* x */";
    CHECK(kindAt("c", l, "#") == T_PREPROC && kindAt("c", l, "stdio") == T_PREPROC && kindAt("c", l, "/*") == T_COMMENT);
    l = "char *s = \"a\\\"b\"; char c = '\\''; x";
    CHECK(kindAt("c", l, "\"a") == T_STRING && kindAt("c", l, "b\"") == T_STRING && kindAt("c", l, ";") == T_OPERATOR);
    CHECK(kindAt("c", l, "'\\''") == T_STRING && kindAt("c", l, "x") == T_PLAIN);
    CHECK(kindAt("c", "retry:", "retry") == T_LABEL && kindAt("c", "std::string x;", "std") == T_PLAIN);
    CHECK(kindAt("c", "WHILE", "WHILE") == T_PLAIN);   // case sensitive
    // multi-line comment state
    int st = 0;
    auto o = hl("c", "a /* start", &st);
    CHECK(st == 1 && o[0] == T_PLAIN && o[2] == T_COMMENT && o.back() == T_COMMENT);
    o = hl("c", "still comment", &st);
    CHECK(st == 1 && o[0] == T_COMMENT && o.back() == T_COMMENT);
    o = hl("c", "end */ int x;", &st);
    CHECK(st == 0 && o[0] == T_COMMENT && o[5] == T_COMMENT && o[7] == T_TYPE);
    st = 0; o = hl("c", "/* a */ b /* c", &st);
    CHECK(st == 1 && o[8] == T_PLAIN);
    CHECK(hl("c", "").empty());
    // C++
    CHECK(kindAt("cpp", "class Foo : public Bar {", "class") == T_KEYWORD && kindAt("cpp", "class Foo : public Bar {", "public") == T_KEYWORD);
    CHECK(kindAt("cpp", "std::vector<int> v; // x", "vector") == T_TYPE);

    // --- Pascal
    CHECK(kindAt("pascal", "BEGIN { c } x := 'it''s' + $FF; (* d *) // e", "BEGIN") == T_KEYWORD);
    l = "BEGIN { c } x := 'it''s' + $FF; (* d *) // e";
    CHECK(kindAt("pascal", l, "{ c }") == T_COMMENT && kindAt("pascal", l, "'it") == T_STRING && kindAt("pascal", l, "s'") == T_STRING);
    CHECK(kindAt("pascal", l, "$FF") == T_NUMBER && kindAt("pascal", l, "(*") == T_COMMENT && kindAt("pascal", l, "// e") == T_COMMENT);
    CHECK(kindAt("pascal", "Integer", "Integer") == T_TYPE && kindAt("pascal", "WriteLn", "WriteLn") == T_FUNC);
    st = 0; hl("pascal", "x { open", &st); CHECK(st == 1);
    hl("pascal", "close } y", &st); CHECK(st == 0);
    st = 0; hl("pascal", "(* open", &st); CHECK(st == 2);
    hl("pascal", "} not closed", &st); CHECK(st == 2);
    hl("pascal", "*)", &st); CHECK(st == 0);
    CHECK(kindAt("pascal", "for i := 1..10 do", "1") == T_NUMBER && kindAt("pascal", "for i := 1..10 do", "10") == T_NUMBER);

    // --- Amiga BASIC
    CHECK(kindAt("amigabasic", "10 PRINT \"hi\" : REM rest", "10") == T_LABEL);
    l = "10 PRINT \"hi\" : rem rest";
    CHECK(kindAt("amigabasic", l, "PRINT") == T_KEYWORD && kindAt("amigabasic", l, "\"hi\"") == T_STRING && kindAt("amigabasic", l, "rem") == T_COMMENT && kindAt("amigabasic", l, "rest") == T_COMMENT);
    CHECK(kindAt("amigabasic", "x=1 ' note", "' note") == T_COMMENT && kindAt("amigabasic", "x=1 ' note", "1") == T_NUMBER);
    CHECK(kindAt("amigabasic", "window 1,\"t\"", "window") == T_KEYWORD && kindAt("amigabasic", "Circle (10,10),5", "Circle") == T_KEYWORD);
    for (const char* k : {"PSET", "LINE", "GOSUB", "SUB", "SHARED"}) CHECK(kindAt("amigabasic", k, k) == T_KEYWORD);
    CHECK(kindAt("amigabasic", "a$ = LEFT$(b$, 2)", "LEFT$") == T_FUNC && kindAt("amigabasic", "a$ = LEFT$(b$, 2)", "a$") == T_PLAIN);
    CHECK(kindAt("amigabasic", "Again:", "Again") == T_LABEL && kindAt("amigabasic", "Again:", ":") == T_LABEL);
    CHECK(kindAt("amigabasic", "x = &HFF + 1.5E3", "&HFF") == T_NUMBER && kindAt("amigabasic", "x = &HFF + 1.5E3", "1.5E3") == T_NUMBER);
    CHECK(kindAt("amigabasic", "GOTO Again", "Again") == T_PLAIN);
    CHECK(kindAt("amigabasic", "REMARK = 3", "REMARK") == T_PLAIN);

    // --- ARexx
    l = "/* hi */ if x = 'a' then say \"b\" ; call Foo; Lbl: n=left(s,3)";
    CHECK(kindAt("arexx", l, "/*") == T_COMMENT && kindAt("arexx", l, "if") == T_KEYWORD && kindAt("arexx", l, "'a'") == T_STRING);
    CHECK(kindAt("arexx", l, "\"b\"") == T_STRING && kindAt("arexx", l, "say") == T_KEYWORD && kindAt("arexx", l, "left") == T_FUNC);
    CHECK(kindAt("arexx", l, "Foo") == T_PLAIN);
    CHECK(kindAt("arexx", "Main: PROCEDURE", "Main") == T_LABEL && kindAt("arexx", "x = 1; y: z", "y") == T_PLAIN);
    for (const char* k : {"ADDRESS", "PARSE", "OPTIONS", "SIGNAL", "RETURN", "EXIT", "SELECT", "WHEN", "OTHERWISE", "END", "DO", "ELSE", "THEN"}) CHECK(kindAt("arexx", k, k) == T_KEYWORD);
    st = 0; hl("arexx", "x /* open", &st); CHECK(st == 1); hl("arexx", "close */", &st); CHECK(st == 0);
    CHECK(kindAt("arexx", "ADDRESS COMMAND 'dir'", "dir") == T_STRING);

    // --- AmigaDOS shell
    l = "IF EXISTS \"RAM:x\" ; test";
    CHECK(kindAt("amigashell", l, "IF") == T_KEYWORD && kindAt("amigashell", l, "EXISTS") == T_KEYWORD && kindAt("amigashell", l, "\"RAM:x\"") == T_STRING && kindAt("amigashell", l, "; test") == T_COMMENT);
    l = "echo \"v=$name ${x}\" >NIL: $RC";
    CHECK(kindAt("amigashell", l, "echo") == T_FUNC && kindAt("amigashell", l, "$name") == T_STRING);
    CHECK(kindAt("amigashell", "echo $name ${x}", "$name") == T_FUNC && kindAt("amigashell", "echo $name ${x}", "${x}") == T_FUNC && kindAt("amigashell", "echo $name ${x}", "x}") == T_FUNC);
    CHECK(kindAt("amigashell", "echo x >NIL:", ">") == T_OPERATOR);
    CHECK(kindAt("amigashell", "LAB loop", "LAB") == T_KEYWORD && kindAt("amigashell", "LAB loop", "loop") == T_LABEL);
    CHECK(kindAt("amigashell", "SKIP loop BACK", "loop") == T_LABEL && kindAt("amigashell", "SKIP loop BACK", "BACK") == T_PLAIN);
    CHECK(kindAt("amigashell", "copy a to b", "copy") == T_FUNC && kindAt("amigashell", "endif", "endif") == T_KEYWORD);
    CHECK(kindAt("amigashell", "; whole line", "whole") == T_COMMENT);
    CHECK(hl("amigashell", "x", &(st = 5)).size() == 1 && st == 0);

    // --- unknown language
    st = 7; o = hl("nope", "int x /* y", &st);
    CHECK(o.size() == 10 && st == 7);
    for (auto k : o) CHECK(k == T_PLAIN);
    CHECK(sm.autoIndent("nope", "  x {", 4, false) == "  ");
    CHECK(!sm.dedentLine("nope", "}"));
    // invalid state value must not crash
    st = 99; hl("c", "abc", &st); CHECK(st == 0);

    // --- autoIndent
    CHECK(sm.autoIndent("c", "  foo();", 4, false) == "  ");
    CHECK(sm.autoIndent("c", "  if (x) {", 4, false) == "      ");
    CHECK(sm.autoIndent("c", "if (x) {   // c", 2, false) == "  ");
    CHECK(sm.autoIndent("c", "\tif (x) {", 4, true) == "\t\t");
    CHECK(sm.autoIndent("c", "x = \"{\";", 4, false) == "");
    CHECK(sm.autoIndent("c", "s = \"a{", 4, false) == "");
    CHECK(sm.autoIndent("c", "  case 1:", 4, false) == "      ");
    CHECK(sm.autoIndent("c", "  default:", 4, false) == "      ");
    CHECK(sm.autoIndent("c", "retry:", 4, false) == "");
    CHECK(sm.autoIndent("c", "x = a ? b :", 4, false) == "");
    CHECK(sm.autoIndent("c", "  /* {", 4, false) == "  ");
    CHECK(sm.autoIndent("c", "", 4, false) == "");
    CHECK(sm.autoIndent("pascal", "  begin", 2, false) == "    ");
    CHECK(sm.autoIndent("pascal", "if x then", 2, false) == "  ");
    CHECK(sm.autoIndent("pascal", "  repeat // go", 2, false) == "    ");
    CHECK(sm.autoIndent("pascal", "  x := 1;", 2, false) == "  ");
    CHECK(sm.autoIndent("pascal", "BEGIN", 3, false) == "   ");
    CHECK(sm.autoIndent("amigabasic", "FOR i=1 TO 3", 4, false) == "    ");
    CHECK(sm.autoIndent("amigabasic", "10 WHILE x", 4, false) == "    ");
    CHECK(sm.autoIndent("amigabasic", "IF x THEN", 4, false) == "    ");
    CHECK(sm.autoIndent("amigabasic", "SUB Foo", 4, false) == "    ");
    CHECK(sm.autoIndent("amigabasic", "PRINT x", 4, false) == "");
    CHECK(sm.autoIndent("arexx", "do i=1 to 3", 4, false) == "    ");
    CHECK(sm.autoIndent("arexx", "if x then do", 4, false) == "    ");
    CHECK(sm.autoIndent("arexx", "  IF x THEN", 2, false) == "    ");
    CHECK(sm.autoIndent("arexx", "ELSE", 2, false) == "  ");
    CHECK(sm.autoIndent("arexx", "SELECT", 2, false) == "  ");
    CHECK(sm.autoIndent("arexx", "OTHERWISE", 2, false) == "  ");
    CHECK(sm.autoIndent("arexx", "when a then", 2, false) == "  ");
    CHECK(sm.autoIndent("arexx", "say 'x' /* do */", 2, false) == "");
    CHECK(sm.autoIndent("amigashell", "IF EXISTS x", 4, false) == "    ");
    CHECK(sm.autoIndent("amigashell", "ELSE", 4, false) == "    ");
    CHECK(sm.autoIndent("amigashell", "skip done", 4, false) == "    ");
    CHECK(sm.autoIndent("amigashell", "echo hi", 4, false) == "");

    // --- dedentLine
    CHECK(sm.dedentLine("c", "}") && sm.dedentLine("c", "  };") && !sm.dedentLine("c", "x }") && !sm.dedentLine("c", ""));
    CHECK(sm.dedentLine("pascal", "End;") && sm.dedentLine("pascal", "  END.") && sm.dedentLine("pascal", "until x") && !sm.dedentLine("pascal", "endx := 1") && !sm.dedentLine("pascal", "ending"));
    CHECK(sm.dedentLine("amigabasic", "NEXT i") && sm.dedentLine("amigabasic", "WEND") && sm.dedentLine("amigabasic", "end sub") && !sm.dedentLine("amigabasic", "PRINT"));
    CHECK(sm.dedentLine("arexx", "END") && sm.dedentLine("arexx", "else") && !sm.dedentLine("arexx", "endpoint"));
    CHECK(sm.dedentLine("amigashell", "ENDIF") && sm.dedentLine("amigashell", "else") && sm.dedentLine("amigashell", "endskip") && !sm.dedentLine("amigashell", "echo"));

    // --- loadText / custom language (Lua-like with docs' example)
    std::string err;
    const char* lua =
        "# Lua\nid lua\nname Lua\next lua\ncase sensitive\ncomment --\nblock --[[ ]]\nstring \" '\nescape \\\nnumber c\n"
        "keywords and break do else elseif end for function if in local nil not or repeat return then until while true false\n"
        "functions print pairs ipairs require\nindent_last then do else repeat\nindent_first function\ndedent end else elseif until\n";
    CHECK(sm.loadText(lua, &err));
    CHECK(sm.ids().size() == 7 && sm.known("lua") && sm.detectByFilename("x.lua") == "lua");
    CHECK(kindAt("lua", "local x = 5 -- c", "local") == T_KEYWORD && kindAt("lua", "local x = 5 -- c", "-- c") == T_COMMENT);
    CHECK(kindAt("lua", "print('x')", "print") == T_FUNC);
    st = 0; hl("lua", "a --[[ b", &st); CHECK(st == 1);
    hl("lua", "]] c", &st); CHECK(st == 0);
    CHECK(sm.autoIndent("lua", "function f()", 2, false) == "  " && sm.autoIndent("lua", "if a then", 2, false) == "  ");
    CHECK(sm.dedentLine("lua", "end"));
    // override same id keeps position and replaces behaviour
    CHECK(sm.loadText("id c\nname My C\next c\nkeywords zork\n", &err));
    CHECK(sm.ids().size() == 7 && sm.ids()[0] == "c" && sm.name("c") == "My C");
    CHECK(kindAt("c", "zork int", "zork") == T_KEYWORD && kindAt("c", "zork int", "int") == T_PLAIN);
    sm.loadBuiltins();   // must not clobber the override
    CHECK(sm.name("c") == "My C");

    // --- malformed input: must return false with message, never crash
    const char* bad[] = {
        "", "# only comment\n", "name X\nkeywords a\n", "id x\nbogus directive\n", "id x\ncase maybe\n",
        "id x\nblock /*\n", "id x\nnumber hex\n", "id x\nlabel what\n", "id\n", "id a b\n", "id bad/id\n",
        "id x\nkeywords\n", "id x\nstring\n", "id " "x\x01" "\n",
    };
    for (const char* b : bad) { err.clear(); CHECK(!sm.loadText(b, &err)); CHECK(!err.empty()); }
    CHECK(!sm.loadText(std::string("id x\n\0junk\n", 12), &err));
    CHECK(!sm.loadText(std::string("id x\nkeywords ") + std::string(5000, 'a') + "\n", &err));
    CHECK(!sm.loadText("id x\nkeywords " + std::string(100, 'a') + "\n", nullptr));
    std::string garbage; srand(1); for (int i = 0; i < 4000; ++i) garbage += (char)(rand() % 255 + 1);
    sm.loadText(garbage, &err);     // either result is fine, must not crash
    CHECK(sm.loadText("id ok\n", nullptr) && sm.ids().size() == 8);
    CHECK(hl("ok", "anything 1 \"s\"").size() == 14);
    CHECK(sm.ids().size() == 8);
    CHECK(sm.loadText("id crlf\r\nname CR\r\next crl\r\nkeywords foo\r\n", &err));
    CHECK(kindAt("crlf", "foo", "foo") == T_KEYWORD && sm.name("crlf") == "CR");

    // --- loadDir
    char tmpl[] = "/tmp/ptsynXXXXXX"; std::string d = mkdtemp(tmpl);
    { std::ofstream(d + "/a.syn") << "id c\nname Dir C\next c\nkeywords foo\n";
      std::ofstream(d + "/b.SYN") << "id ini\nname INI\next ini\ncomment ;\nstring \"\n";
      std::ofstream(d + "/broken.syn") << "id\nwhat\n";
      std::ofstream(d + "/note.txt") << "id nope\n"; }
    SyntaxManager m2; m2.loadBuiltins();
    CHECK(m2.name("c") == "C");
    CHECK(m2.loadDir(d) == 2);
    CHECK(m2.name("c") == "Dir C" && m2.known("ini") && !m2.known("nope"));
    CHECK(m2.detectByFilename("x.ini") == "ini" && m2.ids().size() == 7 && m2.ids().back() == "ini");
    CHECK(m2.loadDir(d + "/missing") == 0);
    // user override loaded before builtins stays
    SyntaxManager m3; CHECK(m3.loadDir(d) == 2); m3.loadBuiltins(); CHECK(m3.name("c") == "Dir C" && m3.ids().size() == 7);
    // shipped files parse (if found) and match the embedded ones
    for (const char* p : {"../support/Syntax", "support/Syntax"}) {
        struct stat sb; if (stat(p, &sb) != 0) continue;
        SyntaxManager m4; CHECK(m4.loadDir(p) == 6);
        CHECK(m4.name("amigabasic") == "Amiga BASIC");
        for (const char* id : {"c", "cpp", "pascal", "amigabasic", "arexx", "amigashell"}) {
            std::vector<uint8_t> a, b; int s1 = 0, s2 = 0; std::string t = "if (x) { REM 12 'a' \"b\" /* y";
            m4.highlightLine(id, t, s1, a); sm.highlightLine(id, t, s2, b);
            if (std::string(id) != "c") CHECK(a == b && s1 == s2);
        }
        break;
    }
    CHECK(!SyntaxManager::formatHelp().empty());

    if (fails) { printf("%d of %d checks FAILED\n", fails, checks); return 1; }
    printf("ALL SYNTAX TESTS PASSED (%d checks)\n", checks);
    return 0;
}
