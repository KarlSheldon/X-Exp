// AiProText - base-14 PostScript font metrics (Courier, Helvetica, Times) for printing/preview. MIT licence.
#pragma once
#include <string>
#include <vector>

namespace pt {

enum FontFamily { FF_COURIER = 0, FF_HELVETICA = 1, FF_TIMES = 2, FF_COUNT = 3 };
const char* fontFamilyName(int family);                 // "Courier", "Helvetica", "Times"
const char* fontFamilyLabel(int family);                // "Courier (fixed)", "Helvetica (sans)", "Times (serif)"
const char* psFontName(int family, bool bold, bool italic);   // e.g. "Times-BoldItalic", "Helvetica-Oblique", "Courier-Bold"
// Advance width of one Latin-1 byte, in 1/1000 em (Courier = 600).
int glyphWidth(int family, bool bold, bool italic, unsigned char c);
// Width of a string in points.
double textWidth(int family, bool bold, bool italic, const std::string& s, double pt);

} // namespace pt
