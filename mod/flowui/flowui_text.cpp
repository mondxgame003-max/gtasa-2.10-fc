#define STB_TRUETYPE_IMPLEMENTATION
#include "../../thirdparty/stb/stb_truetype.h"
#include "flowui_text.h"

namespace flowui {

namespace {
bool IsTall(unsigned c) { return c == 0x0E1B || c == 0x0E1D || c == 0x0E1F || c == 0x0E2C; }   // ป ฝ ฟ ฬ
bool IsDesc(unsigned c) { return c == 0x0E0E || c == 0x0E0F; }                                // ฎ ฏ
bool IsAbove(unsigned c) { return c == 0x0E31 || (c >= 0x0E34 && c <= 0x0E37) || c == 0x0E47 || c == 0x0E4D; }
bool IsBelow(unsigned c) { return c >= 0x0E38 && c <= 0x0E3A; }
bool IsTone(unsigned c) { return c >= 0x0E48 && c <= 0x0E4C; }

unsigned Decode(const std::string &s, size_t &i) {
    unsigned char c = s[i++];
    if (c < 0x80) return c;
    int n = (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : 3;
    unsigned cp = c & (0x3F >> n);
    while (n-- && i < s.size()) cp = (cp << 6) | (s[i++] & 0x3F);
    return cp;
}
}  // namespace

Font::Font() : info_(new stbtt_fontinfo), upm_(1000) {}
Font::~Font() { delete info_; }

bool Font::Load(const unsigned char *ttf) {
    if (!stbtt_InitFont(info_, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) return false;
    float s = stbtt_ScaleForMappingEmToPixels(info_, 1.f);
    upm_ = 1.f / s;
    return true;
}

float Font::Shape(const std::string &u8, std::vector<ShapedGlyph> &out) const {
    out.clear();
    float pen = 0;
    unsigned base = 0; bool hasAbove = false;
    for (size_t i = 0; i < u8.size();) {
        unsigned cp = Decode(u8, i);
        bool mark = IsAbove(cp) || IsBelow(cp) || IsTone(cp);
        if (!mark) { base = cp; hasAbove = false; }
        else {
            bool tall = IsTall(base);
            if (IsBelow(cp)) {
                if (base == 0x0E10 && !out.empty()) { out.back().glyph = stbtt_FindGlyphIndex(info_, 0xF700); }
                else if (base == 0x0E0D && !out.empty()) out.back().glyph = stbtt_FindGlyphIndex(info_, 0xF70F);
                else if (IsDesc(base)) cp = 0xF718 + (cp - 0x0E38);
            } else if (IsAbove(cp)) {
                if (tall) {
                    switch (cp) {
                        case 0x0E31: cp = 0xF710; break;
                        case 0x0E34: cp = 0xF701; break; case 0x0E35: cp = 0xF702; break;
                        case 0x0E36: cp = 0xF703; break; case 0x0E37: cp = 0xF704; break;
                        case 0x0E4D: cp = 0xF711; break; case 0x0E47: cp = 0xF712; break;
                    }
                }
                hasAbove = true;
            } else {  // tone mark
                unsigned k = cp - 0x0E48;
                if (hasAbove) { if (tall) cp = 0xF713 + k; }
                else cp = (tall ? 0xF705 : 0xF70A) + k;
            }
        }
        int g = stbtt_FindGlyphIndex(info_, cp);
        if (!g) g = stbtt_FindGlyphIndex(info_, mark ? 0x25CC : '?');
        int adv, lsb;
        stbtt_GetGlyphHMetrics(info_, g, &adv, &lsb);
        out.push_back({g, pen});
        pen += adv / upm_;
        if (!out.empty() && !mark && out.size() > 1) {  // pair kerning between spacing glyphs
            int k = stbtt_GetGlyphKernAdvance(info_, out[out.size() - 2].glyph, g);
            if (k) { out.back().x += k / upm_; pen += k / upm_; }
        }
    }
    return pen;
}

float Font::Width(const std::string &u8) const { std::vector<ShapedGlyph> g; return Shape(u8, g); }

bool Font::Raster(int glyph, float px, std::vector<unsigned char> &bmp, int &w, int &h, int &xoff, int &yoff) const {
    float s = stbtt_ScaleForMappingEmToPixels(info_, px);
    int x0, y0, x1, y1;
    stbtt_GetGlyphBitmapBox(info_, glyph, s, s, &x0, &y0, &x1, &y1);
    w = x1 - x0; h = y1 - y0; xoff = x0; yoff = y0;
    if (w <= 0 || h <= 0) { w = h = 0; bmp.clear(); return true; }
    bmp.assign((size_t)w * h, 0);
    stbtt_MakeGlyphBitmap(info_, bmp.data(), w, h, w, s, s, glyph);
    return true;
}

}  // namespace flowui
