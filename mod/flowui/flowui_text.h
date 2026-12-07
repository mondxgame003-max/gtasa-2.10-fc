// Font loading, Thai mark placement and glyph rasterising (stb_truetype). No GL here.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct stbtt_fontinfo;

namespace flowui {

struct ShapedGlyph { int glyph; float x; };  // x: pen position in em (1.0 = font size)

class Font {
public:
    Font();
    ~Font();
    bool Load(const unsigned char *ttf);  // data must outlive the Font
    // Places glyphs left to right; Thai marks are swapped for the font's shifted forms (PUA U+F700..F71A).
    float Shape(const std::string &u8, std::vector<ShapedGlyph> &out) const;  // returns width in em
    float Width(const std::string &u8) const;
    // 8-bit coverage bitmap for one glyph at a pixel size; xoff/yoff are relative to the pen / baseline (y down).
    bool Raster(int glyph, float px, std::vector<unsigned char> &bmp, int &w, int &h, int &xoff, int &yoff) const;
    float BaselineOffset() const { return 0.30f; }  // baseline = line centre + this * size

private:
    stbtt_fontinfo *info_;
    float upm_;
};

}  // namespace flowui
