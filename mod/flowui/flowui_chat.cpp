#include "flowui_chat.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace flowui {
namespace {
const float kX = 262.f, kY = 14.f, kRowH = 30.f, kFont = 22.f, kPad = 14.f;
const int kMaxRows = 8, kMaxMsgs = 120, kMaxChars = 144;
enum { H_OPEN = 1, H_SEND, H_CLOSE, H_UP, H_DOWN, H_FIELD };
const Color kWhite = {1, 1, 1, 1}, kAccent = {0.62f, 0.80f, 1.f, 1.f};

Color A(Color c, float a) { c.a *= a < 0 ? 0 : (a > 1 ? 1 : a); return c; }
float Clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
float Ease(float t) { t = Clamp01(t); return 1.f - (1.f - t) * (1.f - t) * (1.f - t); }

unsigned Cp(const std::string &s, size_t i, size_t &len) {
    unsigned char c = (unsigned char)s[i];
    len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
    if (i + len > s.size()) len = s.size() - i;
    unsigned cp = len == 1 ? c : (len == 2 ? c & 0x1F : len == 3 ? c & 0x0F : c & 0x07);
    for (size_t k = 1; k < len; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
    return cp;
}
bool Combining(unsigned c) { return c == 0x0E31 || (c >= 0x0E34 && c <= 0x0E3A) || (c >= 0x0E47 && c <= 0x0E4E); }
bool LeadVowel(unsigned c) { return c >= 0x0E40 && c <= 0x0E44; }
bool NoBreakBefore(unsigned c) { return Combining(c) || c == 0x0E30 || c == 0x0E32 || c == 0x0E33 || c == 0x0E45 || c == 0x0E46 || c == ',' || c == '.' || c == '!' || c == '?'; }
size_t CountCp(const std::string &s) { size_t n = 0, i = 0, l; while (i < s.size()) { Cp(s, i, l); i += l; n++; } return n; }

// {RRGGBB} colour codes
void Parse(const std::string &t, Color def, std::vector<std::pair<Color, std::string>> &out) {
    Color cur = def; std::string buf;
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] == '{' && i + 7 < t.size() + 0 && t[i + 7] == '}') {
            bool hex = true;
            for (int k = 1; k <= 6; k++) hex = hex && isxdigit((unsigned char)t[i + k]);
            if (hex) {
                if (!buf.empty()) { out.push_back({cur, buf}); buf.clear(); }
                unsigned v = (unsigned)strtoul(t.substr(i + 1, 6).c_str(), nullptr, 16);
                cur = {((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f, 1.f};
                i += 7; continue;
            }
        }
        if ((unsigned char)t[i] >= 32 || t[i] == '\t') buf += t[i];
    }
    if (!buf.empty()) out.push_back({cur, buf});
}
}  // namespace

ChatPanel::ChatPanel() { openT_.time = 0.14f; fade_.time = 0.2f; }

void ChatPanel::Add(int kind, unsigned rgb, const std::string &name, const std::string &text) {
    Msg m; m.born = time_;
    Color base = {((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, 1.f};
    std::vector<std::pair<Color, std::string>> parts;
    if (kind == 0) { m.spans.push_back({kAccent, name}); m.spans.push_back({A(kWhite, 0.55f), " : "}); Parse(text, kWhite, parts); }
    else Parse(text, kind == 1 && rgb != 0 ? base : kWhite, parts);
    for (auto &p : parts) m.spans.push_back({p.first, p.second});
    if (m.spans.empty()) return;
    if (scrollRows_ > 0) scrollRows_++;  // keep the lines being read where they are
    msgs_.push_back(m);
    while ((int)msgs_.size() > kMaxMsgs) msgs_.pop_front();
}

void ChatPanel::Resize(int pxW, int pxH) {
    if (pxW < 1 || pxH < 1) return;
    scale_ = pxH / 720.f; vh_ = 720.f; vw_ = pxW / scale_;
}

void ChatPanel::Open() { if (!online_) return; open_ = true; openT_.target = 1.f; blink_ = 0; caret_ = text_.size(); scrollX_ = 0; }
void ChatPanel::Close() { open_ = false; openT_.target = 0.f; scrollRows_ = 0; }

void ChatPanel::Update(float dt) {
    if (dt > 0.1f) dt = 0.1f;
    time_ += dt; blink_ += dt;
    openT_.Update(dt); fade_.Update(dt);
}

void ChatPanel::Wrap(Renderer &r, Msg &m, float maxW) {
    m.rows.clear(); m.wrapW = maxW;
    std::vector<Cluster> cl;
    for (size_t si = 0; si < m.spans.size(); si++) {
        const std::string &s = m.spans[si].t;
        size_t i = 0, l;
        while (i < s.size()) {
            unsigned c = Cp(s, i, l);
            if (!cl.empty() && cl.back().span == (int)si && Combining(c)) { cl.back().s += s.substr(i, l); }
            else {
                Cluster k; k.span = (int)si; k.s = s.substr(i, l); k.w = 0; k.space = c == ' ' || c == '\t';
                k.noBreakBefore = NoBreakBefore(c); k.noBreakAfter = LeadVowel(c);
                cl.push_back(k);
            }
            i += l;
        }
    }
    for (auto &k : cl) k.w = k.space ? r.TextWidth(" ", kFont) : r.TextWidth(k.s, kFont);
    size_t start = 0;
    while (start < cl.size()) {
        float x = 0; size_t i = start, lastSpace = 0, end = cl.size(); bool broke = false;
        for (; i < cl.size(); i++) {
            if (cl[i].space && i > start) lastSpace = i;  // a break can happen at this space
            if (x + cl[i].w > maxW && i > start && !cl[i].space) {
                size_t brk;
                if (lastSpace > start) brk = lastSpace;
                else { brk = i; while (brk > start + 1 && (cl[brk].noBreakBefore || cl[brk - 1].noBreakAfter)) brk--; }
                end = brk; broke = true; break;
            }
            x += cl[i].w;
        }
        std::vector<Span> row;
        for (size_t k = start; k < end; k++) {
            if (row.empty() || m.spans[cl[k].span].c.r != row.back().c.r || m.spans[cl[k].span].c.g != row.back().c.g ||
                m.spans[cl[k].span].c.b != row.back().c.b || (k > start && cl[k].span != cl[k - 1].span && false))
                row.push_back({m.spans[cl[k].span].c, ""});
            row.back().t += cl[k].s;
        }
        if (!row.empty()) m.rows.push_back(row);
        start = end;
        while (broke && start < cl.size() && cl[start].space) start++;  // the space we broke at stays off the next row
        if (!broke) break;
    }
    if (m.rows.empty()) m.rows.push_back(std::vector<Span>());
}

void ChatPanel::DrawIcon(Renderer &r, int id, float cx, float cy, float a) {
    Color c = A(kWhite, a);
    for (int i = 0; i <= 10; i++) {
        float t = i / 10.f;
        if (id == H_UP) { r.FillRect(cx - 8 * t - 1.5f, cy - 5 + 8 * t - 1.5f, 3, 3, 1.5f, c); r.FillRect(cx + 8 * t - 1.5f, cy - 5 + 8 * t - 1.5f, 3, 3, 1.5f, c); }
        else if (id == H_DOWN) { r.FillRect(cx - 8 * t - 1.5f, cy + 5 - 8 * t - 1.5f, 3, 3, 1.5f, c); r.FillRect(cx + 8 * t - 1.5f, cy + 5 - 8 * t - 1.5f, 3, 3, 1.5f, c); }
        else if (id == H_CLOSE) { r.FillRect(cx - 7 + 14 * t - 1.5f, cy - 7 + 14 * t - 1.5f, 3, 3, 1.5f, c); r.FillRect(cx + 7 - 14 * t - 1.5f, cy - 7 + 14 * t - 1.5f, 3, 3, 1.5f, c); }
    }
}

void ChatPanel::Draw(Renderer &r) {
    lastR_ = &r;
    hits_.clear();
    float fa = Clamp01(fade_.cur);
    if (fa < 0.01f) return;
    r.Begin(vw_, vh_);
    r.SetOffset(0, 0);
    float panelW = std::min(680.f, vw_ - kX - 300.f);
    if (panelW < 320.f) panelW = std::min(320.f, vw_ - kX - 10.f);

    // --- lines
    struct RowRef { const Msg *m; int row; };
    std::vector<RowRef> rows;
    for (Msg &m : msgs_) {
        if (m.wrapW != panelW - 2 * kPad) Wrap(r, m, panelW - 2 * kPad);
        for (size_t k = 0; k < m.rows.size(); k++) rows.push_back({&m, (int)k});
    }
    totalRows_ = (int)rows.size();
    int maxScroll = std::max(0, totalRows_ - kMaxRows);
    scrollRows_ = std::max(0, std::min(scrollRows_, maxScroll));
    int last = totalRows_ - scrollRows_, first = std::max(0, last - kMaxRows), n = last - first;
    if (n > 0) {
        float h = n * kRowH + 14.f;
        r.FillRect(kX, kY, panelW, h, 16.f, A({0.03f, 0.03f, 0.04f, 0.38f}, fa));
        r.StrokeRect(kX, kY, panelW, h, 16.f, 1.f, A({1, 1, 1, 0.07f}, fa));
        r.PushClip(kX, kY, panelW, h);
        for (int i = 0; i < n; i++) {
            const RowRef &rr = rows[first + i];
            float age = Clamp01((time_ - rr.m->born) / 0.28f), e = Ease(age);
            float x = kX + kPad - (1.f - e) * 10.f, cy = kY + 7.f + i * kRowH + kRowH / 2.f;
            if (rr.row > 0 && false) x += 0;
            for (const Span &sp : rr.m->rows[rr.row]) {
                r.Text(sp.t, x + 1.2f, cy + 1.4f, kFont, A({0, 0, 0, 0.75f}, e * fa));
                r.Text(sp.t, x, cy, kFont, A(sp.c, e * fa));
                x += r.TextWidth(sp.t, kFont);
            }
        }
        r.PopClip();
        if (maxScroll > 0) {  // thin scroll bar
            float th = std::max(24.f, h * kMaxRows / (float)totalRows_), ty = kY + (h - th) * (1.f - (float)scrollRows_ / maxScroll);
            r.FillRect(kX + panelW - 7, ty, 3, th, 1.5f, A({1, 1, 1, 0.35f}, fa));
        }
    }

    // --- open button / message box
    float e = Ease(openT_.cur), inputY = kY + kMaxRows * kRowH + 14.f + 14.f - (1.f - e) * 6.f;
    float closedW = 96.f, barW = closedW + (panelW - closedW) * e, barH = 50.f;
    if (openT_.cur > 0.01f || open_) {
        r.FillRect(kX, inputY, barW, barH, barH / 2, A({0.05f, 0.05f, 0.06f, 0.86f}, fa));
        r.StrokeRect(kX, inputY, barW, barH, barH / 2, 1.f, A({1, 1, 1, 0.16f}, fa));
    } else {
        float p = pressedId_ == H_OPEN ? 1.f : 0.f;
        r.FillRect(kX + p, inputY + p, closedW - 2 * p, barH - 2 * p, barH / 2, A({0.05f, 0.05f, 0.06f, 0.62f + 0.12f * p}, fa));
        r.StrokeRect(kX + p, inputY + p, closedW - 2 * p, barH - 2 * p, barH / 2, 1.f, A({1, 1, 1, 0.18f}, fa));
    }
    float lbl = 1.f - Clamp01(e * 2.f);
    if (lbl > 0.01f) {
        std::string t = thai_ ? "แชท" : "Chat";
        r.Text(t, kX + (closedW - r.TextWidth(t, 21)) / 2.f, inputY + barH / 2, 21, A(kWhite, lbl * fa));
    }
    if (!open_ && openT_.cur < 0.02f) AddHit(H_OPEN, {kX, inputY, closedW, barH});
    float ca = Clamp01((e - 0.45f) * 1.8f) * fa;
    if (ca > 0.01f) {
        float sendW = 84.f, closeD = 38.f, rpad = 10.f;
        float closeX = kX + barW - rpad - closeD, sendX = closeX - 8.f - sendW;
        float fx = kX + 22.f, fw = sendX - 12.f - fx;
        // field text, scrolls sideways for long messages
        if (lastR_) EnsureCaretVisible(&r);
        r.PushClip(fx, inputY + 4, fw, barH - 8);
        if (text_.empty()) {
            std::string ph = thai_ ? "พิมพ์ข้อความ..." : "Type a message...";
            r.Text(ph, fx, inputY + barH / 2, kFont, A({1, 1, 1, 0.42f}, ca));
        } else {
            r.Text(text_, fx - scrollX_, inputY + barH / 2, kFont, A(kWhite, ca));
        }
        if (open_ && std::fmod(blink_, 1.0f) < 0.6f) {
            float cx = fx - scrollX_ + r.TextWidth(text_.substr(0, caret_), kFont);
            r.FillRect(cx, inputY + 11, 2, barH - 22, 1, A(kWhite, ca));
        }
        r.PopClip();
        float sp = pressedId_ == H_SEND ? 1.5f : 0.f;
        r.FillRect(sendX + sp, inputY + 7 + sp, sendW - 2 * sp, barH - 14 - 2 * sp, (barH - 14) / 2, A({0.96f, 0.96f, 0.96f, 1}, ca));
        std::string st = thai_ ? "ส่ง" : "Send";
        r.Text(st, sendX + (sendW - r.TextWidth(st, 20)) / 2.f, inputY + barH / 2, 20, A({0.07f, 0.07f, 0.08f, 1}, ca));
        float cp = pressedId_ == H_CLOSE ? 1.5f : 0.f;
        r.FillRect(closeX + cp, inputY + (barH - closeD) / 2 + cp, closeD - 2 * cp, closeD - 2 * cp, closeD / 2, A({1, 1, 1, 0.10f}, ca));
        DrawIcon(r, H_CLOSE, closeX + closeD / 2, inputY + barH / 2, ca);
        if (open_) {
            AddHit(H_SEND, {sendX, inputY, sendW, barH});
            AddHit(H_CLOSE, {closeX - 4, inputY, closeD + 12, barH});
            AddHit(H_FIELD, {fx, inputY, fw, barH});
            // scroll buttons beside the box
            float bx = kX + barW + 12.f - (1.f - e) * 10.f, d = 46.f;
            for (int k = 0; k < 2; k++) {
                int id = k == 0 ? H_UP : H_DOWN;
                float p = pressedId_ == id ? 1.5f : 0.f, x = bx + k * (d + 8.f);
                r.FillRect(x + p, inputY + 2 + p, d - 2 * p, d - 2 * p, d / 2, A({0.05f, 0.05f, 0.06f, 0.78f}, ca));
                r.StrokeRect(x + p, inputY + 2 + p, d - 2 * p, d - 2 * p, d / 2, 1.f, A({1, 1, 1, 0.16f}, ca));
                DrawIcon(r, id, x + d / 2, inputY + 2 + d / 2, ca * (maxScroll > 0 ? 1.f : 0.35f));
                AddHit(id, {x, inputY, d, barH});
            }
            AddHit(7, {kX, kY, panelW, kMaxRows * kRowH + 14.f});  // drag the lines
        }
    }
}

void ChatPanel::EnsureCaretVisible(Renderer *r) {
    if (!r) return;
    float panelW = std::min(680.f, vw_ - kX - 300.f);
    if (panelW < 320.f) panelW = std::min(320.f, vw_ - kX - 10.f);
    float fw = panelW - 22.f - (84.f + 8.f + 38.f + 10.f) - 12.f;
    float cx = r->TextWidth(text_.substr(0, caret_), kFont);
    if (cx - scrollX_ > fw - 8.f) scrollX_ = cx - fw + 8.f;
    if (cx - scrollX_ < 0.f) scrollX_ = cx;
    if (scrollX_ < 0.f) scrollX_ = 0.f;
}

int ChatPanel::HitId(float vx, float vy) const {
    for (size_t i = hits_.size(); i-- > 0;) {
        const Rect &q = hits_[i].r;
        if (vx >= q.x && vx <= q.x + q.w && vy >= q.y && vy <= q.y + q.h) return hits_[i].id;
    }
    return 0;
}

bool ChatPanel::HitTest(float px, float py) const {
    if (!Visible()) return false;
    int id = HitId(px / scale_, py / scale_);
    return id != 0 && (id != 7 || open_);
}

bool ChatPanel::Pointer(int action, float px, float py) {
    float x = px / scale_, y = py / scale_;
    if (action == 0) {
        downId_ = HitId(x, y); pressedId_ = downId_; downY_ = y; dragAcc_ = 0; dragging_ = false;
        return downId_ != 0;
    }
    if (downId_ == 0) return false;
    if (action == 1) {
        if (downId_ == 7) {
            dragAcc_ += y - downY_; downY_ = y;
            while (dragAcc_ >= kRowH) { scrollRows_++; dragAcc_ -= kRowH; dragging_ = true; }  // finger down = older lines
            while (dragAcc_ <= -kRowH) { scrollRows_ = std::max(0, scrollRows_ - 1); dragAcc_ += kRowH; dragging_ = true; }
        } else pressedId_ = HitId(x, y) == downId_ ? downId_ : 0;
        return true;
    }
    int id = downId_; bool same = HitId(x, y) == id;
    downId_ = pressedId_ = 0;
    if (!same || dragging_) return true;
    switch (id) {
        case H_OPEN: Open(); break;
        case H_SEND: Send(); break;
        case H_CLOSE: Close(); break;
        case H_UP: scrollRows_ = std::min(scrollRows_ + 3, std::max(0, totalRows_ - kMaxRows)); break;
        case H_DOWN: scrollRows_ = std::max(0, scrollRows_ - 3); break;
        default: break;
    }
    return true;
}

void ChatPanel::Send() {
    std::string t = text_;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    text_.clear(); caret_ = 0; scrollX_ = 0;
    Close();
    if (!t.empty() && onSend) onSend(t);
}

void ChatPanel::TextInput(const char *u8) {
    if (!open_ || !u8) return;
    std::string in;
    for (const char *p = u8; *p; p++) if ((unsigned char)*p >= 32 && *p != 127) in += *p;
    if (in.empty() || CountCp(text_) + CountCp(in) > (size_t)kMaxChars) return;
    text_.insert(caret_, in); caret_ += in.size(); blink_ = 0;
}

void ChatPanel::DeleteBack() {
    if (caret_ == 0) return;
    size_t i = caret_ - 1;
    while (i > 0 && ((unsigned char)text_[i] & 0xC0) == 0x80) i--;
    text_.erase(i, caret_ - i); caret_ = i;
}

void ChatPanel::KeyDown(Key k) {
    if (!open_) return;
    blink_ = 0;
    switch (k) {
        case KEY_BACKSPACE: DeleteBack(); break;
        case KEY_DELETE: if (caret_ < text_.size()) { caret_++; while (caret_ < text_.size() && ((unsigned char)text_[caret_] & 0xC0) == 0x80) caret_++; DeleteBack(); } break;
        case KEY_LEFT: if (caret_ > 0) { caret_--; while (caret_ > 0 && ((unsigned char)text_[caret_] & 0xC0) == 0x80) caret_--; } break;
        case KEY_RIGHT: if (caret_ < text_.size()) { caret_++; while (caret_ < text_.size() && ((unsigned char)text_[caret_] & 0xC0) == 0x80) caret_++; } break;
        case KEY_HOME: caret_ = 0; break;
        case KEY_END: caret_ = text_.size(); break;
        case KEY_ENTER: Send(); break;
        case KEY_ESCAPE: Close(); break;
        default: break;
    }
}

}  // namespace flowui
