// FlowUI: portable launcher + dialog UI (C++11, no GL / OS dependency).
// A platform backend implements Renderer and feeds pointer / text / key events.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "flowui_query.h"

namespace flowui {

struct Color { float r, g, b, a; };

// Coordinates are virtual: height 720, width follows the screen aspect. Text y is the vertical centre of the line.
class Renderer {
public:
    virtual ~Renderer() {}
    virtual void Begin(float vw, float vh) = 0;
    virtual void FillRect(float x, float y, float w, float h, float radius, Color c) = 0;
    virtual void StrokeRect(float x, float y, float w, float h, float radius, float thick, Color c) = 0;
    virtual void Text(const std::string &u8, float x, float cy, float size, Color c) = 0;
    virtual float TextWidth(const std::string &u8, float size) = 0;
    virtual void Image(int tex, float x, float y, float w, float h, Color tint) = 0;
    virtual bool ImageSize(int tex, int &w, int &h) = 0;
    virtual void PushClip(float x, float y, float w, float h) = 0;
    virtual void PopClip() = 0;
    virtual void SetOffset(float dx, float dy) { (void)dx; (void)dy; }  // translate everything drawn afterwards
};

enum DialogStyle { DLG_MSGBOX = 0, DLG_INPUT = 1, DLG_LIST = 2, DLG_PASSWORD = 3, DLG_TABLIST = 4, DLG_TABLIST_HEADERS = 5 };
enum Key { KEY_BACKSPACE, KEY_DELETE, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END, KEY_ENTER, KEY_ESCAPE, KEY_TAB };

struct SavedServer { std::string name, address; };  // address = host:port

struct Settings {
    std::string lang = "th";   // "th" | "en"
    std::string name = "Player";
    bool online = true;
    std::string address;       // text of the IP:PORT field
    std::vector<SavedServer> saved;
};

struct LaunchRequest { bool online; std::string name, host; int port; };

struct Smooth {  // critically damped, frame-rate independent
    float cur = 0, target = 0, vel = 0, time = 0.12f;
    void Snap(float v) { cur = target = v; vel = 0; }
    void Update(float dt);
};

struct TextField {
    std::string text, placeholder;
    size_t caret = 0;
    int maxLen = 64;
    int kind = 0;  // 0 free, 1 address, 2 nick
    bool password = false;
    float scrollX = 0;
};

class App {
public:
    App();
    void SetConfigPath(const std::string &path) { cfgPath_ = path; }
    bool Load();
    bool Save();

    void SetBackground(int tex) { bgTex_ = tex; }
    void SetStatus(const std::string &s) { status_ = s; }
    void SetServerInfo(const ServerInfo &i) { if (i.host == qHost_ && i.port == qPort_) info_ = i; }  // answer of onQuery
    void SetKeyboardLift(bool on) { liftOn_ = on; }  // phones: raise the focused field above the on-screen keyboard
    void Resize(int pxW, int pxH);
    void Update(float dt);
    void Draw(Renderer &r);

    void PointerDown(float px, float py);
    void PointerMove(float px, float py);
    void PointerUp(float px, float py);
    void TextInput(const char *u8);
    void KeyDown(Key k);
    bool WantsKeyboard() const { return focus_ != 0; }

    void ShowLauncher(bool show);
    bool LauncherVisible() const { return launcherAlpha_.target > 0.5f; }
    void ShowDialog(int id, DialogStyle style, const std::string &title, const std::string &body,
                    const std::string &btn1, const std::string &btn2 = "");
    void CloseDialog();
    bool DialogActive() const { return dlgActive_; }
    bool IsAnimating() const { return launcherAlpha_.cur > 0.005f; }  // still fading out
    bool Visible() const { return launcherAlpha_.cur > 0.005f; }

    std::function<void(const LaunchRequest &)> onPlay;
    // button: 1 = left, 0 = right (SA-MP convention); listIndex -1 when not a list
    std::function<void(int id, int button, int listIndex, const std::string &text)> onDialog;
    // The address field settled on a valid IP:PORT (after a short pause): start a query, then call SetServerInfo.
    std::function<void(const std::string &host, int port)> onQuery;
    Settings settings;

private:
    struct Rect { float x, y, w, h; };
    struct Hit { int id; Rect r; };

    // layout / drawing
    void DrawLauncher(Renderer &r, float a);
    void DrawDialog(Renderer &r);
    void DrawField(Renderer &r, TextField &f, int id, Rect rc, float a, float shake);
    void DrawButton(Renderer &r, int id, Rect rc, const std::string &label, bool primary, float a);
    void AddHit(int id, Rect rc) { hits_.push_back({id, rc}); }
    int HitTest(float x, float y) const;
    float Press(int id);
    const char *Tr(int key) const;

    // actions
    void Click(int id);
    void DoPlay();
    void DoSave();
    bool ParseAddress(const std::string &s, std::string &host, int &port) const;
    void Fail(float &shake, const char *msgKey);
    void SetFocus(int id);
    TextField *FieldFor(int id);
    void DialogResult(int button);

    std::string cfgPath_, status_, err_;
    std::vector<std::string> kept_;
    std::map<std::string, std::string> passwords_;
    int bgTex_ = 0;
    float vw_ = 1280, vh_ = 720, scale_ = 1;

    float introT_ = 0, errT_ = 0, blink_ = 0, shakeAddr_ = 0, shakeName_ = 0;
    Smooth launcherAlpha_, modePos_, onlineH_, listScroll_, dlgT_, lift_;
    bool liftOn_ = false;
    float focusCy_ = -1, queryT_ = 0;
    bool queryPending_ = false;
    std::string lastAddr_, qHost_;
    int qPort_ = 0;
    ServerInfo info_;
    std::map<int, Smooth> press_;
    std::vector<Hit> hits_;
    TextField nameF_, addrF_, dlgF_;
    int focus_ = 0, downId_ = 0, pressedId_ = 0;
    float downX_ = 0, downY_ = 0, lastY_ = 0;
    bool dragging_ = false;

    bool dlgActive_ = false, dlgClosing_ = false;
    int dlgId_ = 0, dlgSel_ = -1;
    DialogStyle dlgStyle_ = DLG_MSGBOX;
    std::string dlgTitle_, dlgBody_, dlgB1_, dlgB2_;
    std::vector<std::vector<std::string>> dlgRows_;
    std::vector<std::string> dlgHeader_;
    Smooth dlgScroll_;
};

}  // namespace flowui
