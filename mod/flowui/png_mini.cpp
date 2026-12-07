#include "png_mini.h"
#include <cstdlib>
#include <cstring>
namespace flowui {
namespace {
struct Bits {
    Bits(const uint8_t *src, size_t len) : p(src), n(len) {}
    const uint8_t *p; size_t n, pos = 0; uint32_t buf = 0; int cnt = 0; bool err = false;
    int bit() {
        if (cnt == 0) { if (pos >= n) { err = true; return 0; } buf = p[pos++]; cnt = 8; }
        int b = buf & 1; buf >>= 1; cnt--; return b;
    }
    int bits(int k) { int v = 0; for (int i = 0; i < k; i++) v |= bit() << i; return v; }
};
struct Huff { uint16_t count[16], symbol[288]; };
void Build(Huff &h, const uint8_t *len, int n) {
    uint16_t offs[16];
    memset(h.count, 0, sizeof h.count);
    for (int i = 0; i < n; i++) h.count[len[i]]++;
    offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + h.count[i];
    for (int s = 0; s < n; s++) if (len[s]) h.symbol[offs[len[s]]++] = (uint16_t)s;
}
int Decode(Bits &b, const Huff &h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        code |= b.bit();
        int count = h.count[len];
        if (code - count < first) return h.symbol[index + (code - first)];
        index += count; first += count; first <<= 1; code <<= 1;
    }
    return -1;
}
const uint16_t kLBase[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
const uint16_t kLExt[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
const uint16_t kDBase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
const uint16_t kDExt[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};

bool Codes(Bits &b, std::vector<uint8_t> &out, const Huff &lc, const Huff &dc) {
    for (;;) {
        int s = Decode(b, lc);
        if (s < 0 || b.err) return false;
        if (s < 256) out.push_back((uint8_t)s);
        else if (s == 256) return true;
        else {
            s -= 257; if (s >= 29) return false;
            int len = kLBase[s] + b.bits(kLExt[s]);
            int ds = Decode(b, dc); if (ds < 0 || ds >= 30) return false;
            size_t dist = kDBase[ds] + b.bits(kDExt[ds]);
            if (dist > out.size()) return false;
            size_t from = out.size() - dist;
            for (int i = 0; i < len; i++) out.push_back(out[from + i]);
        }
    }
}

bool Inflate(const uint8_t *src, size_t n, std::vector<uint8_t> &out) {
    Bits b(src, n);
    int last;
    do {
        last = b.bit();
        int type = b.bits(2);
        if (type == 0) {
            b.cnt = 0;
            if (b.pos + 4 > n) return false;
            unsigned len = src[b.pos] | (src[b.pos + 1] << 8); b.pos += 4;
            if (b.pos + len > n) return false;
            out.insert(out.end(), src + b.pos, src + b.pos + len); b.pos += len;
        } else if (type == 1) {
            uint8_t l[320]; Huff lc, dc;
            int i = 0; for (; i < 144; i++) l[i] = 8; for (; i < 256; i++) l[i] = 9; for (; i < 280; i++) l[i] = 7; for (; i < 288; i++) l[i] = 8;
            Build(lc, l, 288);
            for (i = 0; i < 30; i++) l[i] = 5;
            Build(dc, l, 30);
            if (!Codes(b, out, lc, dc)) return false;
        } else if (type == 2) {
            static const uint8_t order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            int nlen = b.bits(5) + 257, ndist = b.bits(5) + 1, ncode = b.bits(4) + 4;
            if (nlen > 286 || ndist > 30) return false;
            uint8_t lens[320] = {0}; Huff lc, dc;
            for (int i = 0; i < ncode; i++) lens[order[i]] = (uint8_t)b.bits(3);
            Build(lc, lens, 19);
            uint8_t all[320] = {0};
            int idx = 0;
            while (idx < nlen + ndist) {
                int s = Decode(b, lc); if (s < 0 || b.err) return false;
                if (s < 16) all[idx++] = (uint8_t)s;
                else {
                    int rep, v = 0;
                    if (s == 16) { if (!idx) return false; v = all[idx - 1]; rep = 3 + b.bits(2); }
                    else if (s == 17) rep = 3 + b.bits(3);
                    else rep = 11 + b.bits(7);
                    if (idx + rep > nlen + ndist) return false;
                    while (rep--) all[idx++] = (uint8_t)v;
                }
            }
            Build(lc, all, nlen);
            Build(dc, all + nlen, ndist);
            if (!Codes(b, out, lc, dc)) return false;
        } else return false;
    } while (!last);
    return !b.err;
}
uint32_t BE32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
}  // namespace

bool DecodePng(const uint8_t *d, size_t size, int &w, int &h, std::vector<uint8_t> &rgba) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    if (size < 33 || memcmp(d, sig, 8)) return false;
    std::vector<uint8_t> z; int depth = 0, ctype = 0, interlace = 0;
    for (size_t p = 8; p + 12 <= size;) {
        uint32_t len = BE32(d + p); const uint8_t *t = d + p + 4;
        if (p + 12 + len > size) return false;
        if (!memcmp(t, "IHDR", 4)) { w = (int)BE32(t + 4); h = (int)BE32(t + 8); depth = t[12]; ctype = t[13]; interlace = t[16]; }
        else if (!memcmp(t, "IDAT", 4)) z.insert(z.end(), t + 4, t + 4 + len);
        else if (!memcmp(t, "IEND", 4)) break;
        p += 12 + len;
    }
    if (depth != 8 || interlace || (ctype != 2 && ctype != 6) || w <= 0 || h <= 0 || z.size() < 3) return false;
    std::vector<uint8_t> raw; raw.reserve((size_t)w * h * 4 + h);
    if (!Inflate(z.data() + 2, z.size() - 2, raw)) return false;
    int bpp = ctype == 6 ? 4 : 3; size_t stride = (size_t)w * bpp;
    if (raw.size() < (stride + 1) * h) return false;
    std::vector<uint8_t> img(stride * h);
    for (int y = 0; y < h; y++) {
        const uint8_t *in = &raw[y * (stride + 1)]; uint8_t f = *in++;
        uint8_t *cur = &img[y * stride]; const uint8_t *up = y ? cur - stride : nullptr;
        for (size_t x = 0; x < stride; x++) {
            int a = x >= (size_t)bpp ? cur[x - bpp] : 0, b = up ? up[x] : 0, c = (up && x >= (size_t)bpp) ? up[x - bpp] : 0, v = in[x];
            switch (f) {
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: { int pp = a + b - c, pa = abs(pp - a), pb = abs(pp - b), pc = abs(pp - c); v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c); break; }
                default: break;
            }
            cur[x] = (uint8_t)v;
        }
    }
    rgba.resize((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        rgba[i * 4] = img[i * bpp]; rgba[i * 4 + 1] = img[i * bpp + 1]; rgba[i * 4 + 2] = img[i * bpp + 2];
        rgba[i * 4 + 3] = bpp == 4 ? img[i * bpp + 3] : 255;
    }
    return true;
}
}  // namespace flowui
