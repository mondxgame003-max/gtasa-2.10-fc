// FlowUI chat: the always-visible chat lines (top left) and the message box that slides open when the player taps Chat.
#pragma once
#include <deque>
#include <functional>
#include <string>
#include <vector>
#include "flowui.h"

namespace flowui {

class ChatPanel {
public:
    ChatPanel();
    // kind 0: player chat (name + text), 1: server message (text may hold {RRGGBB} colour codes, rgb is its default colour)
    void Add(int kind, unsigned rgb, const std::string &name, const std::string &text);
    void SetOnline(bool on) { online_ = on; fade_.target = on ? 1.f : 0.f; if (!on) Close(); }
    void SetThai(bool th) { thai_ = th; }
    void Resize(int pxW, int pxH);
    void Update(float dt);
    void Draw(Renderer &r);
    bool Visible() const { return online_ || fade_.cur > 0.01f; }
    bool Online() const { return online_; }
    bool InputOpen() const { return open_; }          // keys and text belong to the panel
    bool HitTest(float px, float py) const;           // pixels: is there a button / the box under this point
    bool Pointer(int action, float px, float py);     // 0 down, 1 move, 2 up (pixels); true when consumed
    void TextInput(const char *u8);
    void KeyDown(Key k);
    void Open();
    void Close();
    std::function<void(const std::string &)> onSend;  // UTF-8 message (a leading '/' is a command)

private:
    struct Span { Color c; std::string t; };
    struct Cluster { int span; std::string s; float w; bool space, noBreakBefore, noBreakAfter; };
    struct Msg { std::vector<Span> spans; float born = 0, wrapW = -1; std::vector<std::vector<Span>> rows; };
    struct Rect { float x, y, w, h; };
    struct Hit { int id; Rect r; };

    void Wrap(Renderer &r, Msg &m, float maxW);
    void DrawIcon(Renderer &r, int id, float cx, float cy, float a);
    void AddHit(int id, Rect rc) { hits_.push_back({id, rc}); }
    int HitId(float vx, float vy) const;
    void Send();
    void DeleteBack();
    void EnsureCaretVisible(Renderer *r);

    std::deque<Msg> msgs_;
    std::vector<Hit> hits_;
    std::string text_;
    size_t caret_ = 0;
    float scrollX_ = 0, blink_ = 0, time_ = 0, scale_ = 1, vw_ = 1280, vh_ = 720;
    int scrollRows_ = 0, downId_ = 0, pressedId_ = 0, totalRows_ = 0;
    float downY_ = 0, dragAcc_ = 0;
    bool online_ = false, open_ = false, thai_ = true, dragging_ = false;
    Smooth openT_, fade_;
    Renderer *lastR_ = nullptr;
};

}  // namespace flowui
