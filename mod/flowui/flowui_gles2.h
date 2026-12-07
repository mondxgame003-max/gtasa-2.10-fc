// OpenGL ES 2 backend for flowui::Renderer. Saves and restores the GL state it touches, so it can draw inside the game's frame.
#pragma once
#include <map>
#include <vector>
#include "flowui.h"
#include "flowui_text.h"

namespace flowui {

class GLES2Renderer : public Renderer {
public:
    GLES2Renderer();
    bool Init(const Font *font);           // GL context must be current
    void Shutdown();
    int CreateTexture(const unsigned char *rgba, int w, int h);  // > 0 on success
    void SetTarget(int pxW, int pxH) { pxW_ = pxW; pxH_ = pxH; }
    void BeginFrame();                     // save GL state, set UI state
    void EndFrame();                       // restore GL state

    void Begin(float vw, float vh) override { vw_ = vw; vh_ = vh; scale_ = vh > 0 ? pxH_ / vh : 1; }
    void FillRect(float x, float y, float w, float h, float radius, Color c) override { Solid(x, y, w, h, radius, 0, c); }
    void StrokeRect(float x, float y, float w, float h, float radius, float thick, Color c) override { Solid(x, y, w, h, radius, thick, c); }
    void Text(const std::string &u8, float x, float cy, float size, Color c) override;
    float TextWidth(const std::string &u8, float size) override { return font_ ? font_->Width(u8) * size : 0; }
    void Image(int tex, float x, float y, float w, float h, Color tint) override;
    bool ImageSize(int tex, int &w, int &h) override;
    void PushClip(float x, float y, float w, float h) override;
    void PopClip() override;
    void SetOffset(float, float dy) override { FlushGlyphs(); offY_ = dy; ApplyClip(); }

private:
    struct Prog { unsigned id = 0; int uView = -1, uHalf = -1, uRadius = -1, uThick = -1, uAA = -1, uColor = -1, uTex = -1, uAlphaOnly = -1; };
    struct GlyphInfo { float u0, v0, u1, v1; int w, h, xoff, yoff; };
    struct Tex { unsigned id; int w, h; };
    struct Rect { float x, y, w, h; };
    struct Saved;

    void Solid(float x, float y, float w, float h, float radius, float thick, Color c);
    void DrawTextured(const float *verts, int count, unsigned tex, Color c, bool alphaOnly);
    void ApplyClip();
    const GlyphInfo *Glyph(int glyph, int px);
    void FlushGlyphs();
    void ResetAtlas();
    unsigned Compile(const char *vs, const char *fs, Prog &p);

    const Font *font_ = nullptr;
    Prog solid_, tex_;
    unsigned atlas_ = 0;
    int atlasX_ = 0, atlasY_ = 0, atlasRow_ = 0;
    std::map<unsigned long long, GlyphInfo> glyphs_;
    std::map<unsigned long long, bool> empty_;
    std::vector<float> batch_;             // x, y, u, v per vertex
    std::vector<Tex> textures_;
    std::vector<Rect> clips_;
    Saved *saved_ = nullptr;
    int pxW_ = 1, pxH_ = 1;
    float vw_ = 1280, vh_ = 720, scale_ = 1, offY_ = 0;
};

}  // namespace flowui
