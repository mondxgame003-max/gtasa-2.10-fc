#include "flowui_gles2.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#ifdef __APPLE__
#include <OpenGLES/ES2/gl.h>
#else
#include <GLES2/gl2.h>
#endif

namespace flowui {

namespace {
const int kAtlas = 1024;
const char *kVS =
    "attribute vec2 aPos; attribute vec2 aUV; uniform vec2 uView; varying vec2 vUV;\n"
    "void main(){ vUV = aUV; gl_Position = vec4(aPos.x / uView.x * 2.0 - 1.0, 1.0 - aPos.y / uView.y * 2.0, 0.0, 1.0); }\n";
const char *kPrec =
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n";
const char *kFSSolid =  // vUV carries the position relative to the rect centre
    "varying vec2 vUV; uniform vec2 uHalf; uniform float uRadius; uniform float uThick; uniform float uAA; uniform vec4 uColor;\n"
    "void main(){ vec2 q = abs(vUV) - (uHalf - vec2(uRadius));\n"
    "  float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - uRadius; float a;\n"
    "  if (uThick > 0.0) { float dd = abs(d + uThick * 0.5) - uThick * 0.5; a = clamp(0.5 - dd / uAA, 0.0, 1.0); }\n"
    "  else a = clamp(0.5 - d / uAA, 0.0, 1.0);\n"
    "  gl_FragColor = vec4(uColor.rgb, uColor.a * a); }\n";
const char *kFSTex =
    "varying vec2 vUV; uniform sampler2D uTex; uniform vec4 uColor; uniform float uAlphaOnly;\n"
    "void main(){ vec4 t = texture2D(uTex, vUV);\n"
    "  gl_FragColor = uAlphaOnly > 0.5 ? vec4(uColor.rgb, uColor.a * t.a) : t * uColor; }\n";
}  // namespace

struct GLES2Renderer::Saved {
    GLint prog, arrayBuf, elemBuf, activeTex, tex0, vp[4], scissor[4], srcRGB, dstRGB, srcA, dstA, eqRGB, eqA, attrib[4];
    GLboolean blend, depth, cull, scissorOn, stencil, dither, colorMask[4], depthMask;
};

GLES2Renderer::GLES2Renderer() {}

unsigned GLES2Renderer::Compile(const char *vs, const char *fs, Prog &p) {
    auto sh = [](GLenum type, const std::string &src) {
        GLuint s = glCreateShader(type); const char *c = src.c_str();
        glShaderSource(s, 1, &c, nullptr); glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512]; glGetShaderInfoLog(s, sizeof log, nullptr, log); fprintf(stderr, "flowui shader: %s\n", log); glDeleteShader(s); return 0u; }
        return (unsigned)s;
    };
    unsigned v = sh(GL_VERTEX_SHADER, vs), f = sh(GL_FRAGMENT_SHADER, std::string(kPrec) + fs);
    if (!v || !f) return 0;
    GLuint id = glCreateProgram();
    glAttachShader(id, v); glAttachShader(id, f);
    glBindAttribLocation(id, 0, "aPos"); glBindAttribLocation(id, 1, "aUV");
    glLinkProgram(id);
    GLint ok = 0; glGetProgramiv(id, GL_LINK_STATUS, &ok);
    glDeleteShader(v); glDeleteShader(f);
    if (!ok) { glDeleteProgram(id); return 0; }
    p.id = id;
    p.uView = glGetUniformLocation(id, "uView"); p.uHalf = glGetUniformLocation(id, "uHalf");
    p.uRadius = glGetUniformLocation(id, "uRadius"); p.uThick = glGetUniformLocation(id, "uThick");
    p.uAA = glGetUniformLocation(id, "uAA"); p.uColor = glGetUniformLocation(id, "uColor");
    p.uTex = glGetUniformLocation(id, "uTex"); p.uAlphaOnly = glGetUniformLocation(id, "uAlphaOnly");
    return id;
}

bool GLES2Renderer::Init(const Font *font) {
    font_ = font;
    if (!Compile(kVS, kFSSolid, solid_) || !Compile(kVS, kFSTex, tex_)) return false;
    GLint prevTex = 0; glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    GLuint t; glGenTextures(1, &t); atlas_ = t;
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, kAtlas, kAtlas, 0, GL_ALPHA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    return true;
}

void GLES2Renderer::Shutdown() {
    for (size_t i = 0; i < textures_.size(); i++) { GLuint t = textures_[i].id; glDeleteTextures(1, &t); }
    textures_.clear();
    if (atlas_) { GLuint t = atlas_; glDeleteTextures(1, &t); atlas_ = 0; }
    if (solid_.id) glDeleteProgram(solid_.id);
    if (tex_.id) glDeleteProgram(tex_.id);
    solid_ = tex_ = Prog(); glyphs_.clear(); empty_.clear();
}

int GLES2Renderer::CreateTexture(const unsigned char *rgba, int w, int h) {
    GLint prev = 0; glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    GLuint t; glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, prev);
    textures_.push_back({t, w, h});
    return (int)textures_.size();
}

bool GLES2Renderer::ImageSize(int tex, int &w, int &h) {
    if (tex < 1 || tex > (int)textures_.size()) return false;
    w = textures_[tex - 1].w; h = textures_[tex - 1].h; return true;
}

void GLES2Renderer::BeginFrame() {
    if (!saved_) saved_ = new Saved;
    Saved &s = *saved_;
    glGetIntegerv(GL_CURRENT_PROGRAM, &s.prog); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s.arrayBuf);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &s.elemBuf); glGetIntegerv(GL_ACTIVE_TEXTURE, &s.activeTex);
    glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex0);
    glGetIntegerv(GL_VIEWPORT, s.vp); glGetIntegerv(GL_SCISSOR_BOX, s.scissor);
    glGetIntegerv(GL_BLEND_SRC_RGB, &s.srcRGB); glGetIntegerv(GL_BLEND_DST_RGB, &s.dstRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &s.srcA); glGetIntegerv(GL_BLEND_DST_ALPHA, &s.dstA);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &s.eqRGB); glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s.eqA);
    s.blend = glIsEnabled(GL_BLEND); s.depth = glIsEnabled(GL_DEPTH_TEST); s.cull = glIsEnabled(GL_CULL_FACE);
    s.scissorOn = glIsEnabled(GL_SCISSOR_TEST); s.stencil = glIsEnabled(GL_STENCIL_TEST); s.dither = glIsEnabled(GL_DITHER);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.colorMask); glGetBooleanv(GL_DEPTH_WRITEMASK, &s.depthMask);
    for (int i = 0; i < 4; i++) glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &s.attrib[i]);

    glViewport(0, 0, pxW_, pxH_);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_STENCIL_TEST); glDisable(GL_SCISSOR_TEST); glDisable(GL_DITHER);
    glDepthMask(GL_FALSE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindBuffer(GL_ARRAY_BUFFER, 0); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (int i = 0; i < 4; i++) { if (i < 2) glEnableVertexAttribArray(i); else glDisableVertexAttribArray(i); }
    clips_.clear();
    offY_ = 0;
}

void GLES2Renderer::EndFrame() {
    if (!saved_) return;
    Saved &s = *saved_;
    FlushGlyphs();
    glUseProgram(s.prog);
    glBindBuffer(GL_ARRAY_BUFFER, s.arrayBuf); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.elemBuf);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, s.tex0); glActiveTexture(s.activeTex);
    glViewport(s.vp[0], s.vp[1], s.vp[2], s.vp[3]); glScissor(s.scissor[0], s.scissor[1], s.scissor[2], s.scissor[3]);
    glBlendEquationSeparate(s.eqRGB, s.eqA); glBlendFuncSeparate(s.srcRGB, s.dstRGB, s.srcA, s.dstA);
    auto en = [](GLenum cap, GLboolean on) { if (on) glEnable(cap); else glDisable(cap); };
    en(GL_BLEND, s.blend); en(GL_DEPTH_TEST, s.depth); en(GL_CULL_FACE, s.cull); en(GL_SCISSOR_TEST, s.scissorOn);
    en(GL_STENCIL_TEST, s.stencil); en(GL_DITHER, s.dither);
    glColorMask(s.colorMask[0], s.colorMask[1], s.colorMask[2], s.colorMask[3]); glDepthMask(s.depthMask);
    for (int i = 0; i < 4; i++) { if (s.attrib[i]) glEnableVertexAttribArray(i); else glDisableVertexAttribArray(i); }
}

void GLES2Renderer::ApplyClip() {
    if (clips_.empty()) { glDisable(GL_SCISSOR_TEST); return; }
    float x0 = 0, y0 = 0, x1 = vw_, y1 = vh_;
    for (size_t i = 0; i < clips_.size(); i++) {
        x0 = std::max(x0, clips_[i].x); y0 = std::max(y0, clips_[i].y);
        x1 = std::min(x1, clips_[i].x + clips_[i].w); y1 = std::min(y1, clips_[i].y + clips_[i].h);
    }
    int px = (int)std::floor(x0 * scale_), pw = std::max(0, (int)std::ceil(x1 * scale_) - px);
    int pyTop = (int)std::floor(y0 * scale_), ph = std::max(0, (int)std::ceil(y1 * scale_) - pyTop);
    glEnable(GL_SCISSOR_TEST);
    glScissor(px, pxH_ - pyTop - ph, pw, ph);
}

void GLES2Renderer::PushClip(float x, float y, float w, float h) { FlushGlyphs(); clips_.push_back({x, y + offY_, w, h}); ApplyClip(); }
void GLES2Renderer::PopClip() { FlushGlyphs(); if (!clips_.empty()) clips_.pop_back(); ApplyClip(); }

void GLES2Renderer::Solid(float x, float y, float w, float h, float radius, float thick, Color c) {
    if (c.a <= 0.002f || w <= 0 || h <= 0) return;
    FlushGlyphs();
    y += offY_;
    float m = 2.f / scale_, r = std::min(radius, std::min(w, h) / 2.f), cx = x + w / 2, cy = y + h / 2, hw = w / 2 + m, hh = h / 2 + m;
    const float v[] = {cx - hw, cy - hh, -hw, -hh, cx + hw, cy - hh, hw, -hh, cx - hw, cy + hh, -hw, hh,
                       cx + hw, cy - hh, hw, -hh, cx + hw, cy + hh, hw, hh, cx - hw, cy + hh, -hw, hh};
    glUseProgram(solid_.id);
    glUniform2f(solid_.uView, vw_, vh_); glUniform2f(solid_.uHalf, w / 2, h / 2);
    glUniform1f(solid_.uRadius, r); glUniform1f(solid_.uThick, thick); glUniform1f(solid_.uAA, 1.f / scale_);
    glUniform4f(solid_.uColor, c.r, c.g, c.b, c.a);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, v); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, v + 2);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void GLES2Renderer::DrawTextured(const float *v, int count, unsigned tex, Color c, bool alphaOnly) {
    glUseProgram(tex_.id);
    glUniform2f(tex_.uView, vw_, vh_); glUniform1i(tex_.uTex, 0);
    glUniform4f(tex_.uColor, c.r, c.g, c.b, c.a); glUniform1f(tex_.uAlphaOnly, alphaOnly ? 1.f : 0.f);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, v); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, v + 2);
    glDrawArrays(GL_TRIANGLES, 0, count);
}

void GLES2Renderer::Image(int tex, float x, float y, float w, float h, Color c) {
    if (tex < 1 || tex > (int)textures_.size()) return;
    FlushGlyphs();
    y += offY_;
    const float v[] = {x, y, 0, 0, x + w, y, 1, 0, x, y + h, 0, 1, x + w, y, 1, 0, x + w, y + h, 1, 1, x, y + h, 0, 1};
    DrawTextured(v, 6, textures_[tex - 1].id, c, false);
}

void GLES2Renderer::ResetAtlas() { glyphs_.clear(); empty_.clear(); atlasX_ = atlasY_ = atlasRow_ = 0; }

const GLES2Renderer::GlyphInfo *GLES2Renderer::Glyph(int glyph, int px) {
    unsigned long long key = ((unsigned long long)glyph << 16) | (unsigned)px;
    std::map<unsigned long long, GlyphInfo>::iterator it = glyphs_.find(key);
    if (it != glyphs_.end()) return &it->second;
    if (empty_.count(key)) return nullptr;
    std::vector<unsigned char> bmp; int w, h, xo, yo;
    font_->Raster(glyph, (float)px, bmp, w, h, xo, yo);
    if (w <= 0 || h <= 0) { empty_[key] = true; return nullptr; }
    if (atlasX_ + w + 1 > kAtlas) { atlasX_ = 0; atlasY_ += atlasRow_ + 1; atlasRow_ = 0; }
    if (atlasY_ + h + 1 > kAtlas) { FlushGlyphs(); ResetAtlas(); }
    GLint prev = 0; glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, atlasX_, atlasY_, w, h, GL_ALPHA, GL_UNSIGNED_BYTE, bmp.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, prev);
    GlyphInfo gi = {(float)atlasX_ / kAtlas, (float)atlasY_ / kAtlas, (float)(atlasX_ + w) / kAtlas, (float)(atlasY_ + h) / kAtlas, w, h, xo, yo};
    atlasX_ += w + 1; atlasRow_ = std::max(atlasRow_, h);
    return &(glyphs_[key] = gi);
}

static Color gBatchColor;

void GLES2Renderer::FlushGlyphs() {
    if (batch_.empty()) return;
    DrawTextured(batch_.data(), (int)batch_.size() / 4, atlas_, gBatchColor, true);
    batch_.clear();
}

void GLES2Renderer::Text(const std::string &u8, float x, float cy, float size, Color c) {
    if (!font_ || c.a <= 0.002f || u8.empty()) return;
    FlushGlyphs();
    gBatchColor = c;
    cy += offY_;
    int px = std::max(6, (int)std::lround(size * scale_));
    std::vector<ShapedGlyph> g; font_->Shape(u8, g);
    float baseY = std::round((cy + font_->BaselineOffset() * size) * scale_);
    for (size_t i = 0; i < g.size(); i++) {
        const GlyphInfo *gi = Glyph(g[i].glyph, px);
        if (!gi) continue;
        float gx = std::round((x + g[i].x * size) * scale_) + gi->xoff, gy = baseY + gi->yoff;
        float x0 = gx / scale_, y0 = gy / scale_, x1 = (gx + gi->w) / scale_, y1 = (gy + gi->h) / scale_;
        const float q[] = {x0, y0, gi->u0, gi->v0, x1, y0, gi->u1, gi->v0, x0, y1, gi->u0, gi->v1,
                           x1, y0, gi->u1, gi->v0, x1, y1, gi->u1, gi->v1, x0, y1, gi->u0, gi->v1};
        batch_.insert(batch_.end(), q, q + 24);
    }
    FlushGlyphs();
}

}  // namespace flowui
