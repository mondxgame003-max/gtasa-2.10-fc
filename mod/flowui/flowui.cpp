#include "flowui.h"

static float gDlgTopY = 0.f;  // top of the dialog as last drawn: the keyboard lift must not push it off the screen

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace flowui {

namespace {

const float kColW = 440.f, kOnlineFull = 250.f, kRowH = 42.f, kListH = 126.f;
enum { ID_SEG_OFF = 1, ID_SEG_ON, ID_NAME, ID_ADDR, ID_SAVE, ID_PLAY, ID_LANG, ID_ROW = 100, ID_DEL = 200,
       ID_DLG_B1 = 300, ID_DLG_B2, ID_DLG_FIELD, ID_DLG_ITEM = 400, ID_FOCUS_ANIM = 1000 };
enum { S_OFFLINE, S_ONLINE, S_NAME, S_ADDR, S_SAVED, S_SAVE, S_PLAY, S_EMPTY, S_BADADDR, S_BADNAME, S_SUB, S_LANG,
       S_NAMEPH, S_ADDRPH, S_OFFNOTE, S_CHECKING, S_UNREACH, S_COUNT };
const char *kStr[S_COUNT][2] = {
    {"Offline", "ออฟไลน์"}, {"Online", "ออนไลน์"}, {"Player name", "ชื่อผู้เล่น"}, {"Server address", "ที่อยู่เซิร์ฟเวอร์"},
    {"Saved servers", "เซิร์ฟเวอร์ที่บันทึกไว้"}, {"Save", "บันทึก"}, {"PLAY", "เล่น"},
    {"No saved servers yet", "ยังไม่มีเซิร์ฟเวอร์ที่บันทึกไว้"}, {"Use the format IP:PORT", "รูปแบบต้องเป็น IP:PORT"},
    {"Name must be 3-24 letters, digits or _", "ชื่อต้องมี 3-24 ตัว ใช้ตัวอักษร ตัวเลข หรือ _"},
    {"SA-MP LAUNCHER", "ตัวเปิดเกม SA-MP"}, {"TH", "EN"}, {"Your name", "ชื่อของคุณ"}, {"127.0.0.1:7777", "127.0.0.1:7777"},
    {"", ""}, {"Checking server...", "กำลังตรวจสอบเซิร์ฟเวอร์..."}, {"Server unreachable", "ติดต่อเซิร์ฟเวอร์ไม่ได้"}};

float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float EaseOut(float t) { t = 1 - t; return 1 - t * t * t; }
Color A(Color c, float a) { c.a *= a; return c; }
Color Mix(Color a, Color b, float t) { return {Lerp(a.r, b.r, t), Lerp(a.g, b.g, t), Lerp(a.b, b.b, t), Lerp(a.a, b.a, t)}; }

const Color kWhite = {0.96f, 0.96f, 0.96f, 1}, kBlack = {0.05f, 0.05f, 0.05f, 1}, kSub = {0.62f, 0.62f, 0.62f, 1},
            kDim = {0.52f, 0.52f, 0.52f, 1}, kLine = {1, 1, 1, 0.12f}, kLineHi = {1, 1, 1, 0.6f}, kFill = {1, 1, 1, 0.055f},
            kPanel = {0.07f, 0.07f, 0.07f, 0.97f};

// ---- UTF-8 ----
size_t NextCp(const std::string &s, size_t i) {
    if (i >= s.size()) return s.size();
    i++;
    while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
    return i;
}
size_t PrevCp(const std::string &s, size_t i) {
    if (i == 0) return 0;
    i--;
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
    return i;
}
unsigned DecodeCp(const std::string &s, size_t i) {
    unsigned char c = s[i];
    int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : 3;
    unsigned cp = n == 0 ? c : (c & (0x3F >> n));
    for (int k = 1; k <= n && i + k < s.size(); k++) cp = (cp << 6) | (s[i + k] & 0x3F);
    return cp;
}
size_t CpCount(const std::string &s) { size_t n = 0; for (size_t i = 0; i < s.size(); i = NextCp(s, i)) n++; return n; }

std::string StripColors(const std::string &s) {  // SA-MP {RRGGBB}
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '{' && i + 7 < s.size() + 0 && s[i + 7] == '}') {
            bool hex = true;
            for (int k = 1; k <= 6; k++) hex = hex && isxdigit((unsigned char)s[i + k]);
            if (hex) { i += 7; continue; }
        }
        o += s[i];
    }
    return o;
}

std::vector<std::string> Split(const std::string &s, char d) {
    std::vector<std::string> v; std::string cur;
    for (char c : s) { if (c == d) { v.push_back(cur); cur.clear(); } else cur += c; }
    v.push_back(cur);
    return v;
}

std::vector<std::string> Wrap(Renderer &r, const std::string &text, float size, float maxW) {
    std::vector<std::string> out;
    for (const std::string &para : Split(text, '\n')) {
        std::string line; size_t lastSpace = std::string::npos;
        for (size_t i = 0; i < para.size();) {
            size_t n = NextCp(para, i);
            std::string t = line + para.substr(i, n - i);
            if (r.TextWidth(t, size) > maxW && !line.empty()) {
                if (lastSpace != std::string::npos) {
                    out.push_back(line.substr(0, lastSpace));
                    line = line.substr(lastSpace + 1);
                } else { out.push_back(line); line.clear(); }
                lastSpace = std::string::npos;
                line += para.substr(i, n - i);
            } else {
                if (para[i] == ' ') lastSpace = line.size();
                line = t;
            }
            i = n;
        }
        out.push_back(line);
    }
    return out;
}

bool ValidNick(const std::string &n) {
    if (n.size() < 3 || n.size() > 24) return false;
    for (char c : n) if (!(isalnum((unsigned char)c) || c == '_' || c == '[' || c == ']' || c == '$' || c == '=' || c == '@' || c == '.' || c == '(' || c == ')')) return false;
    return true;
}

std::string KeyOf(const std::string &addr) {
    std::string k = "s_";
    for (char c : addr) k += isalnum((unsigned char)c) ? c : '_';
    return k;
}

std::string Trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

}  // namespace

void Smooth::Update(float dt) {
    if (dt <= 0) return;
    float w = 2.f / time, x = w * dt;
    float e = 1.f / (1.f + x + 0.48f * x * x + 0.235f * x * x * x);
    float d = cur - target, tmp = (vel + w * d) * dt;
    vel = (vel - w * tmp) * e;
    cur = target + (d + tmp) * e;
}

App::App() {
    launcherAlpha_.Snap(1);
    launcherAlpha_.time = 0.25f;
    modePos_.Snap(1); modePos_.time = 0.16f;
    onlineH_.Snap(kOnlineFull); onlineH_.time = 0.2f;
    listScroll_.time = 0.1f; dlgScroll_.time = 0.1f; dlgT_.time = 0.14f;
    nameF_.kind = 2; nameF_.maxLen = 24;
    addrF_.kind = 1; addrF_.maxLen = 64;
    dlgF_.maxLen = 64;
}

const char *App::Tr(int key) const { return kStr[key][settings.lang == "en" ? 0 : 1]; }

// ---------------- config (connect.cfg, same keys as libflownet) ----------------
bool App::Load() {
    std::ifstream f(cfgPath_.c_str());
    if (!f) { nameF_.text = settings.name; nameF_.caret = nameF_.text.size(); return false; }
    std::string line, active;
    std::map<std::string, std::string> servers;
    std::vector<std::string> order;
    kept_.clear(); passwords_.clear(); settings.saved.clear();
    while (std::getline(f, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = Trim(line.substr(0, eq)), v = Trim(line.substr(eq + 1));
        if (k == "name") settings.name = v;
        else if (k == "lang") settings.lang = (v == "en") ? "en" : "th";
        else if (k == "mode") settings.online = (v != "offline");
        else if (k == "active") active = v;
        else if (k == "address") {}  // written by Save() for libflownet; the launcher uses its own field
        else if (k.compare(0, 7, "server.") == 0) { servers[k.substr(7)] = v; order.push_back(k.substr(7)); }
        else if (k.compare(0, 9, "password.") == 0) passwords_[k.substr(9)] = v;
        else kept_.push_back(line);
    }
    for (const std::string &k : order) settings.saved.push_back({servers[k], servers[k]});
    if (servers.count(active)) settings.address = servers[active];
    else if (!settings.saved.empty()) settings.address = settings.saved[0].address;
    nameF_.text = settings.name; nameF_.caret = nameF_.text.size();
    addrF_.text = settings.address; addrF_.caret = addrF_.text.size();
    modePos_.Snap(settings.online ? 1 : 0);
    onlineH_.Snap(settings.online ? kOnlineFull : 0);
    return true;
}

bool App::Save() {
    if (cfgPath_.empty()) return false;
    std::ofstream f(cfgPath_.c_str(), std::ios::trunc);
    if (!f) return false;
    std::string active;
    for (const SavedServer &s : settings.saved) if (s.address == addrF_.text) active = KeyOf(s.address);
    f << "# Flow Launcher settings (also read by libflownet)\n"
      << "name=" << settings.name << "\nlang=" << settings.lang << "\nmode=" << (settings.online ? "online" : "offline")
      << "\nactive=" << active << "\naddress=" << addrF_.text << "\n";
    for (const SavedServer &s : settings.saved) f << "server." << KeyOf(s.address) << "=" << s.address << "\n";
    for (std::map<std::string, std::string>::const_iterator it = passwords_.begin(); it != passwords_.end(); ++it)
        f << "password." << it->first << "=" << it->second << "\n";
    for (const std::string &l : kept_) f << l << "\n";
    return true;
}

// ---------------- events ----------------
void App::Resize(int pxW, int pxH) {
    if (pxW < 1 || pxH < 1) return;
    scale_ = pxH / 720.f;
    vh_ = 720.f; vw_ = pxW / scale_;
}

void App::Update(float dt) {
    dt = Clamp(dt, 0.f, 0.05f);
    introT_ += dt; blink_ += dt;
    errT_ = std::max(0.f, errT_ - dt / 3.f);
    shakeAddr_ = std::max(0.f, shakeAddr_ - dt * 2.5f);
    shakeName_ = std::max(0.f, shakeName_ - dt * 2.5f);
    modePos_.target = settings.online ? 1.f : 0.f;
    onlineH_.target = settings.online ? kOnlineFull : 0.f;
    float maxS = std::max(0.f, settings.saved.size() * kRowH - kListH);
    listScroll_.target = Clamp(listScroll_.target, 0.f, maxS);
    if (addrF_.text != lastAddr_) { lastAddr_ = addrF_.text; queryT_ = 0; queryPending_ = true; info_ = ServerInfo(); }
    if (queryPending_ && settings.online) {
        queryT_ += dt;
        std::string h; int p;
        if (queryT_ > 0.6f) {
            queryPending_ = false;
            if (ParseAddress(addrF_.text, h, p)) { qHost_ = h; qPort_ = p; info_ = ServerInfo(); info_.state = 1; info_.host = h; info_.port = p; if (onQuery) onQuery(h, p); }
        }
    }
    lift_.time = 0.18f;
    lift_.target = (liftOn_ && focus_ != 0 && focusCy_ > 0) ? std::min(0.f, 0.30f * vh_ - focusCy_) : 0.f;
    if (dlgActive_ && !dlgClosing_)
        lift_.target = std::max(lift_.target, std::min(0.f, 12.f - gDlgTopY));  // keep the dialog's title on screen
    lift_.Update(dt);
    launcherAlpha_.Update(dt); modePos_.Update(dt); onlineH_.Update(dt); listScroll_.Update(dt);
    dlgT_.target = (dlgActive_ && !dlgClosing_) ? 1.f : 0.f;
    dlgT_.Update(dt); dlgScroll_.Update(dt);
    if (dlgClosing_ && dlgT_.cur < 0.02f) { dlgActive_ = dlgClosing_ = false; }
    for (std::map<int, Smooth>::iterator it = press_.begin(); it != press_.end(); ++it) {
        it->second.time = 0.07f;
        it->second.target = it->first >= ID_FOCUS_ANIM ? (focus_ == it->first - ID_FOCUS_ANIM ? 1.f : 0.f)
                                                       : (it->first == pressedId_ ? 1.f : 0.f);
        it->second.Update(dt);
    }
}

float App::Press(int id) { return press_[id].cur; }

int App::HitTest(float x, float y) const {
    y -= lift_.cur;
    for (size_t i = hits_.size(); i-- > 0;) {
        const Hit &h = hits_[i];
        if (dlgActive_ && !dlgClosing_ && h.id < ID_DLG_B1) continue;
        if (x >= h.r.x && x <= h.r.x + h.r.w && y >= h.r.y && y <= h.r.y + h.r.h) return h.id;
    }
    return 0;
}

TextField *App::FieldFor(int id) {
    return id == ID_NAME ? &nameF_ : id == ID_ADDR ? &addrF_ : id == ID_DLG_FIELD ? &dlgF_ : nullptr;
}

void App::SetFocus(int id) { focus_ = id; blink_ = 0; }

void App::PointerDown(float px, float py) {
    float x = px / scale_, y = py / scale_;
    downId_ = pressedId_ = HitTest(x, y);
    downX_ = x; downY_ = lastY_ = y; dragging_ = false;
    if (downId_ == ID_NAME || downId_ == ID_ADDR || downId_ == ID_DLG_FIELD) {
        SetFocus(downId_);
        TextField *f = FieldFor(downId_); f->caret = f->text.size();
    } else if (downId_ < ID_ROW || downId_ == ID_PLAY) {
        if (downId_ != ID_SAVE && downId_ != ID_PLAY && downId_ != ID_LANG) SetFocus(0);
    }
}

void App::PointerMove(float px, float py) {
    float x = px / scale_, y = py / scale_;
    if (!pressedId_) return;
    if (!dragging_ && std::fabs(y - downY_) > 8.f &&
        ((downId_ >= ID_ROW && downId_ < ID_DEL + 100) || downId_ >= ID_DLG_ITEM)) dragging_ = true;
    if (dragging_) {
        Smooth &s = downId_ >= ID_DLG_ITEM ? dlgScroll_ : listScroll_;
        float lim = downId_ >= ID_DLG_ITEM ? std::max(0.f, (float)dlgRows_.size() * kRowH - 7 * kRowH)
                                            : std::max(0.f, settings.saved.size() * kRowH - kListH);
        s.target = Clamp(s.target - (y - lastY_), 0.f, lim);
        s.cur = s.target;  // follow the finger directly
        s.vel = 0;
    }
    lastY_ = y;
    (void)x;
}

void App::PointerUp(float px, float py) {
    float x = px / scale_, y = py / scale_;
    int id = HitTest(x, y);
    int d = downId_;
    pressedId_ = downId_ = 0;
    if (!dragging_ && d && d == id) Click(id);
    dragging_ = false;
}

void App::TextInput(const char *u8) {
    TextField *f = FieldFor(focus_);
    if (!f || !u8) return;
    std::string in(u8);
    for (size_t i = 0; i < in.size(); i = NextCp(in, i)) {
        unsigned cp = DecodeCp(in, i);
        bool ok = cp >= 32 && cp != 127;
        if (f->kind == 1) ok = cp < 128 && (isalnum((int)cp) || cp == '.' || cp == ':' || cp == '-');
        if (f->kind == 2) ok = cp < 128 && (isalnum((int)cp) || strchr("_[]$=@.()", (int)cp));
        if (!ok || (int)CpCount(f->text) >= f->maxLen) continue;
        f->text.insert(f->caret, in.substr(i, NextCp(in, i) - i));
        f->caret += NextCp(in, i) - i;
    }
    blink_ = 0;
}

void App::KeyDown(Key k) {
    TextField *f = FieldFor(focus_);
    blink_ = 0;
    if (k == KEY_ENTER) { if (dlgActive_) DialogResult(1); else DoPlay(); return; }
    if (k == KEY_ESCAPE) { if (dlgActive_ && !dlgB2_.empty()) DialogResult(0); else SetFocus(0); return; }
    if (k == KEY_TAB && !dlgActive_) { SetFocus(focus_ == ID_NAME && settings.online ? ID_ADDR : ID_NAME); return; }
    if (!f) return;
    if (k == KEY_BACKSPACE && f->caret > 0) { size_t p = PrevCp(f->text, f->caret); f->text.erase(p, f->caret - p); f->caret = p; }
    else if (k == KEY_DELETE && f->caret < f->text.size()) f->text.erase(f->caret, NextCp(f->text, f->caret) - f->caret);
    else if (k == KEY_LEFT) f->caret = PrevCp(f->text, f->caret);
    else if (k == KEY_RIGHT) f->caret = NextCp(f->text, f->caret);
    else if (k == KEY_HOME) f->caret = 0;
    else if (k == KEY_END) f->caret = f->text.size();
}

// ---------------- actions ----------------
bool App::ParseAddress(const std::string &s0, std::string &host, int &port) const {
    std::string s = Trim(s0);
    size_t c = s.rfind(':');
    host = c == std::string::npos ? s : s.substr(0, c);
    std::string p = c == std::string::npos ? "7777" : s.substr(c + 1);
    if (host.empty() || p.empty() || p.size() > 5) return false;
    for (char ch : host) if (!(isalnum((unsigned char)ch) || ch == '.' || ch == '-')) return false;
    for (char ch : p) if (!isdigit((unsigned char)ch)) return false;
    port = atoi(p.c_str());
    return port >= 1 && port <= 65535;
}

void App::Fail(float &shake, const char *msgKey) {
    shake = 1.f; errT_ = 1.f; err_ = msgKey;
    blink_ = 0;
}

void App::DoSave() {
    std::string h; int p;
    if (!ParseAddress(addrF_.text, h, p)) { Fail(shakeAddr_, Tr(S_BADADDR)); return; }
    std::string a = h + ":" + std::to_string(p);
    addrF_.text = a; addrF_.caret = a.size();
    for (const SavedServer &s : settings.saved) if (s.address == a) { Save(); return; }
    settings.saved.insert(settings.saved.begin(), {a, a});
    listScroll_.target = 0;
    Save();
}

void App::DoPlay() {
    settings.name = nameF_.text;
    if (!ValidNick(settings.name)) { Fail(shakeName_, Tr(S_BADNAME)); return; }
    LaunchRequest req{settings.online, settings.name, "", 0};
    if (settings.online) {
        if (!ParseAddress(addrF_.text, req.host, req.port)) { Fail(shakeAddr_, Tr(S_BADADDR)); return; }
        DoSave();
        settings.address = addrF_.text;
    }
    Save();
    SetFocus(0);
    if (onPlay) onPlay(req);
}

void App::Click(int id) {
    if (id == ID_SEG_OFF || id == ID_SEG_ON) { settings.online = id == ID_SEG_ON; if (settings.online) { queryPending_ = true; queryT_ = 0.5f; } if (!settings.online && focus_ == ID_ADDR) SetFocus(0); Save(); }
    else if (id == ID_LANG) { settings.lang = settings.lang == "th" ? "en" : "th"; Save(); }
    else if (id == ID_SAVE) DoSave();
    else if (id == ID_PLAY) DoPlay();
    else if (id >= ID_DEL && id < ID_DEL + 100) {
        size_t i = id - ID_DEL;
        if (i < settings.saved.size()) { settings.saved.erase(settings.saved.begin() + i); Save(); }
    } else if (id >= ID_ROW && id < ID_ROW + 100) {
        size_t i = id - ID_ROW;
        if (i < settings.saved.size()) { addrF_.text = settings.saved[i].address; addrF_.caret = addrF_.text.size(); queryT_ = 0.55f; }
    } else if (id == ID_DLG_B1) DialogResult(1);
    else if (id == ID_DLG_B2) DialogResult(0);
    else if (id >= ID_DLG_ITEM) dlgSel_ = id - ID_DLG_ITEM;
}

void App::ShowLauncher(bool show) { launcherAlpha_.target = show ? 1.f : 0.f; if (show) introT_ = 0; else SetFocus(0); }

void App::ShowDialog(int id, DialogStyle style, const std::string &title, const std::string &body,
                     const std::string &b1, const std::string &b2) {
    dlgId_ = id; dlgStyle_ = style; dlgTitle_ = StripColors(title); dlgBody_ = StripColors(body);
    dlgB1_ = b1; dlgB2_ = b2; dlgSel_ = -1; dlgF_ = TextField(); dlgF_.maxLen = 64;
    dlgF_.password = style == DLG_PASSWORD;
    dlgRows_.clear(); dlgHeader_.clear(); dlgScroll_.Snap(0);
    if (style == DLG_LIST || style == DLG_TABLIST || style == DLG_TABLIST_HEADERS) {
        std::vector<std::string> lines = Split(dlgBody_, '\n');
        for (size_t i = 0; i < lines.size(); i++) {
            if (lines[i].empty() && i + 1 == lines.size()) break;
            std::vector<std::string> cols = style == DLG_LIST ? std::vector<std::string>(1, lines[i]) : Split(lines[i], '\t');
            if (style == DLG_TABLIST_HEADERS && i == 0) dlgHeader_ = cols; else dlgRows_.push_back(cols);
        }
        dlgSel_ = dlgRows_.empty() ? -1 : 0;
    }
    if (style == DLG_INPUT || style == DLG_PASSWORD) SetFocus(ID_DLG_FIELD);
    dlgActive_ = true; dlgClosing_ = false;
    dlgT_.Snap(0);
}

void App::CloseDialog() { if (dlgActive_) { dlgClosing_ = true; if (focus_ == ID_DLG_FIELD) SetFocus(0); } }

void App::DialogResult(int button) {
    if (!dlgActive_ || dlgClosing_) return;
    int id = dlgId_, sel = dlgSel_;
    std::string text = dlgF_.text;
    CloseDialog();
    if (onDialog) onDialog(id, button, sel, text);
}

// ---------------- drawing ----------------
void App::Draw(Renderer &r) {
    hits_.clear();
    focusCy_ = -1;
    r.Begin(vw_, vh_);
    r.SetOffset(0, 0);
    if (launcherAlpha_.cur > 0.01f) DrawLauncher(r, Clamp(launcherAlpha_.cur, 0.f, 1.f));
    if (dlgActive_) DrawDialog(r);
}

void App::DrawButton(Renderer &r, int id, Rect rc, const std::string &label, bool primary, float a) {
    float p = Press(id);
    rc.x += p * 2; rc.y += p * 2; rc.w -= p * 4; rc.h -= p * 4;
    float rad = rc.h / 2.f;
    if (primary) r.FillRect(rc.x, rc.y, rc.w, rc.h, rad, A(Mix(kWhite, {0.8f, 0.8f, 0.8f, 1}, p), a));
    else { r.FillRect(rc.x, rc.y, rc.w, rc.h, rad, A({1, 1, 1, 0.06f + 0.08f * p}, a)); r.StrokeRect(rc.x, rc.y, rc.w, rc.h, rad, 1, A(kLine, a)); }
    float tw = r.TextWidth(label, 20);
    r.Text(label, rc.x + (rc.w - tw) / 2, rc.y + rc.h / 2, 20, A(primary ? kBlack : kWhite, a));
    AddHit(id, rc);
}

void App::DrawField(Renderer &r, TextField &f, int id, Rect rc, float a, float shake) {
    rc.x += std::sin(shake * 30.f) * 10.f * shake;
    float fo = Press(ID_FOCUS_ANIM + id);
    if (focus_ == id) focusCy_ = rc.y + rc.h / 2;
    r.FillRect(rc.x, rc.y, rc.w, rc.h, 12, A({1, 1, 1, 0.05f + 0.03f * fo}, a));
    r.StrokeRect(rc.x, rc.y, rc.w, rc.h, 12, 1, A(Mix(kLine, kLineHi, fo), a));
    std::string shown = f.text;
    size_t caretB = f.caret;
    if (f.password) { shown.assign(CpCount(f.text), '*'); caretB = CpCount(f.text.substr(0, f.caret)); }
    float inner = rc.w - 28, cx = r.TextWidth(shown.substr(0, caretB), 20);
    if (cx - f.scrollX > inner - 4) f.scrollX = cx - inner + 4;
    if (cx < f.scrollX) f.scrollX = cx;
    if (r.TextWidth(shown, 20) <= inner) f.scrollX = 0;
    r.PushClip(rc.x + 14, rc.y, inner, rc.h);
    if (shown.empty()) r.Text(f.placeholder, rc.x + 14, rc.y + rc.h / 2, 20, A(kDim, a));
    else r.Text(shown, rc.x + 14 - f.scrollX, rc.y + rc.h / 2, 20, A(kWhite, a));
    if (focus_ == id && std::fmod(blink_, 1.0f) < 0.55f)
        r.FillRect(rc.x + 14 - f.scrollX + cx, rc.y + rc.h / 2 - 12, 2, 24, 1, A(kWhite, a));
    r.PopClip();
    AddHit(id, rc);
}

void App::DrawLauncher(Renderer &r, float a) {
    int iw, ih;
    if (bgTex_ && r.ImageSize(bgTex_, iw, ih)) {
        float s = std::max(vw_ / iw, vh_ / ih), w = iw * s, h = ih * s;
        r.Image(bgTex_, (vw_ - w) / 2, (vh_ - h) / 2, w, h, {1, 1, 1, a});
    } else {
        for (int i = 0; i < 12; i++) { float t = i / 11.f; r.FillRect(0, vh_ * i / 12, vw_, vh_ / 12 + 1, 0, {Lerp(0.11f, 0.03f, t), Lerp(0.11f, 0.03f, t), Lerp(0.11f, 0.03f, t), a}); }
    }
    r.FillRect(0, 0, vw_, vh_, 0, {0, 0, 0, 0.5f * a});
    r.SetOffset(0, lift_.cur);

    float W = std::min(kColW, vw_ - 48), x0 = (vw_ - W) / 2;
    float oh = onlineH_.cur, total = 100 + 24 + 44 + 18 + 70 + oh + 22 + 52;
    float top = (vh_ - total) / 2;
    auto E = [&](int i) { return EaseOut(Clamp((introT_ - i * 0.07f) / 0.5f, 0.f, 1.f)); };
    auto Y = [&](int i) { return (1 - E(i)) * 16.f; };

    { float e = E(0) * a, y = top + Y(0);
      float tw = r.TextWidth("FLOW", 56); r.Text("FLOW", x0 + (W - tw) / 2, y + 34, 56, A(kWhite, e));
      std::string sub = status_.empty() ? Tr(S_SUB) : status_;
      int st = (status_.empty() && settings.online) ? info_.state : 0;
      if (st == 1) sub = Tr(S_CHECKING);
      else if (st == 3) sub = Tr(S_UNREACH);
      else if (st == 2) {
          std::string tail = "   -   " + std::to_string(info_.players) + "/" + std::to_string(info_.maxPlayers) + "   -   " + std::to_string(info_.pingMs) + " ms";
          std::string name = StripColors(info_.hostname);
          while (!name.empty() && r.TextWidth(name + "..." + tail, 17) > W - 30) name.erase(PrevCp(name, name.size()));
          sub = (name == StripColors(info_.hostname) ? name : name + "...") + tail;
      }
      float sw = r.TextWidth(sub, 17), dotW = st ? 18.f : 0.f, sx = x0 + (W - sw - dotW) / 2;
      if (st) {  // status dot: solid = online, pulsing = checking, ring = unreachable
          float pulse = st == 1 ? 0.35f + 0.35f * (0.5f + 0.5f * std::sin(blink_ * 5.f)) : 1.f;
          if (st == 3) r.StrokeRect(sx, y + 82 - 5, 10, 10, 5, 1.5f, A(kSub, e));
          else r.FillRect(sx, y + 82 - 5, 10, 10, 5, A(kWhite, e * pulse));
      }
      r.Text(sub, sx + dotW, y + 82, 17, A(st == 2 ? kWhite : kSub, e)); }

    { float e = E(0) * a; Rect rc{vw_ - 24 - 64, 24, 64, 36};
      r.FillRect(rc.x, rc.y, rc.w, rc.h, 18, A({1, 1, 1, 0.06f + 0.08f * Press(ID_LANG)}, e));
      r.StrokeRect(rc.x, rc.y, rc.w, rc.h, 18, 1, A(kLine, e));
      float tw = r.TextWidth(Tr(S_LANG), 16); r.Text(Tr(S_LANG), rc.x + (rc.w - tw) / 2, rc.y + 18, 16, A(kWhite, e));
      AddHit(ID_LANG, rc); }

    float y = top + 124;
    { float e = E(1) * a, yy = y + Y(1); Rect rc{x0, yy, W, 44};
      r.FillRect(rc.x, rc.y, rc.w, rc.h, 22, A({1, 1, 1, 0.06f}, e));
      r.StrokeRect(rc.x, rc.y, rc.w, rc.h, 22, 1, A(kLine, e));
      float pw = W / 2 - 6;
      r.FillRect(x0 + 3 + modePos_.cur * (W / 2), yy + 3, pw + 3, 38, 19, A(kWhite, e));
      const char *labels[2] = {Tr(S_OFFLINE), Tr(S_ONLINE)};
      for (int i = 0; i < 2; i++) {
          float t = Clamp(1.f - std::fabs(modePos_.cur - i), 0.f, 1.f);
          float tw = r.TextWidth(labels[i], 18);
          r.Text(labels[i], x0 + i * W / 2 + (W / 2 - tw) / 2, yy + 22, 18, A(Mix(kWhite, kBlack, t), e));
          AddHit(ID_SEG_OFF + i, {x0 + i * W / 2, yy, W / 2, 44});
      } }

    y += 44 + 18;
    { float e = E(2) * a, yy = y + Y(2);
      r.Text(Tr(S_NAME), x0 + 4, yy + 8, 17, A(kSub, e));
      nameF_.placeholder = Tr(S_NAMEPH);
      DrawField(r, nameF_, ID_NAME, {x0, yy + 22, W, 48}, e, shakeName_); }

    y += 70;
    if (oh > 1.f) {
        float e = E(3) * a * Clamp(modePos_.cur, 0.f, 1.f);
        r.PushClip(x0 - 6, y, W + 12, oh);
        float a0 = y + 14 + Y(3);
        r.Text(Tr(S_ADDR), x0 + 4, a0 + 8, 17, A(kSub, e));
        addrF_.placeholder = Tr(S_ADDRPH);
        DrawField(r, addrF_, ID_ADDR, {x0, a0 + 22, W - 100, 48}, e, shakeAddr_);
        DrawButton(r, ID_SAVE, {x0 + W - 92, a0 + 22, 92, 48}, Tr(S_SAVE), false, e);
        float a1 = a0 + 70 + 10;
        r.Text(Tr(S_SAVED), x0 + 4, a1 + 8, 17, A(kSub, e));
        float ly = a1 + 22;
        if (settings.saved.empty()) {
            r.Text(Tr(S_EMPTY), x0 + 4, ly + 20, 17, A(kDim, e));
        } else {
            r.PushClip(x0, ly, W, kListH);
            for (size_t i = 0; i < settings.saved.size(); i++) {
                float ry = ly + i * kRowH - listScroll_.cur;
                if (ry > ly + kListH || ry + 38 < ly) continue;
                int rid = ID_ROW + (int)i;
                float p = Press(rid);
                bool cur = settings.saved[i].address == addrF_.text;
                r.FillRect(x0, ry, W, 38, 10, A({1, 1, 1, 0.05f + 0.07f * p + (cur ? 0.05f : 0)}, e));
                if (cur) r.StrokeRect(x0, ry, W, 38, 10, 1, A(kLineHi, e));
                r.Text(settings.saved[i].address, x0 + 14, ry + 19, 18, A(kWhite, e));
                r.Text("x", x0 + W - 22, ry + 19, 18, A(kSub, e));
                AddHit(rid, {x0, ry, W - 40, 38});
                AddHit(ID_DEL + (int)i, {x0 + W - 40, ry, 40, 38});
            }
            r.PopClip();
        }
        r.PopClip();
    }

    y += oh + 22;
    { float e = E(4) * a, yy = y + Y(4);
      DrawButton(r, ID_PLAY, {x0, yy, W, 52}, Tr(S_PLAY), true, e);
      float ea = Clamp(errT_ * 3.f, 0.f, 1.f) * a;
      if (ea > 0.01f) { float tw = r.TextWidth(err_, 16); r.Text(err_, x0 + (W - tw) / 2, yy + 52 + 22, 16, A({1, 1, 1, 0.8f}, ea)); } }
}

void App::DrawDialog(Renderer &r) {
    float a = Clamp(dlgT_.cur, 0.f, 1.f);
    bool list = dlgStyle_ >= DLG_LIST && dlgStyle_ != DLG_PASSWORD;
    float W = std::min(list && dlgStyle_ != DLG_LIST ? 620.f : 480.f, vw_ - 48), pad = 24;
    std::vector<std::string> lines;
    if (!list) lines = Wrap(r, dlgBody_, 19, W - 2 * pad);
    int vis = (int)std::min<size_t>(dlgRows_.size(), 7);
    float contentH = list ? vis * kRowH + (dlgHeader_.empty() ? 0 : 30) + 28
                          : lines.size() * 26.f + 28 + ((dlgStyle_ == DLG_INPUT || dlgStyle_ == DLG_PASSWORD) ? 48 + 12 : 0);
    float H = 56 + contentH + 76, x = (vw_ - W) / 2, y = (vh_ - H) / 2 + (1 - a) * 24;
    gDlgTopY = y - lift_.cur;  // un-lifted top
    r.SetOffset(0, 0);
    r.FillRect(0, 0, vw_, vh_, 0, {0, 0, 0, 0.58f * a});
    r.SetOffset(0, lift_.cur);
    r.FillRect(x, y, W, H, 18, A(kPanel, a));
    r.StrokeRect(x, y, W, H, 18, 1, A(kLine, a));
    r.FillRect(x + pad, y + 28 - 4, 8, 8, 4, A(kWhite, a));
    r.Text(dlgTitle_, x + pad + 20, y + 28, 20, A(kWhite, a));
    r.FillRect(x, y + 56, W, 1, 0, A(kLine, a));

    float cy = y + 56 + 14;
    if (!list) {
        for (size_t i = 0; i < lines.size(); i++) r.Text(lines[i], x + pad, cy + 13 + i * 26, 19, A({0.88f, 0.88f, 0.88f, 1}, a));
        cy += lines.size() * 26.f + 12;
        if (dlgStyle_ == DLG_INPUT || dlgStyle_ == DLG_PASSWORD) DrawField(r, dlgF_, ID_DLG_FIELD, {x + pad, cy, W - 2 * pad, 48}, a, 0);
    } else {
        size_t cols = dlgHeader_.size();
        for (size_t i = 0; i < dlgRows_.size(); i++) cols = std::max(cols, dlgRows_[i].size());
        std::vector<float> cw(cols ? cols : 1, 0.f);
        for (size_t c = 0; c < cols; c++) {
            if (c < dlgHeader_.size()) cw[c] = std::max(cw[c], r.TextWidth(dlgHeader_[c], 16));
            for (size_t i = 0; i < dlgRows_.size(); i++) if (c < dlgRows_[i].size()) cw[c] = std::max(cw[c], r.TextWidth(dlgRows_[i][c], 19));
            cw[c] += 28;
        }
        float inW = W - 2 * pad, sum = 0; for (float v : cw) sum += v;
        if (sum > inW) for (float &v : cw) v *= inW / sum;
        if (!dlgHeader_.empty()) {
            float hx = x + pad + 14;
            for (size_t c = 0; c < dlgHeader_.size(); c++) { r.Text(dlgHeader_[c], hx, cy + 12, 16, A(kSub, a)); hx += cw[c]; }
            cy += 30;
        }
        r.PushClip(x + pad, cy, inW, vis * kRowH);
        for (size_t i = 0; i < dlgRows_.size(); i++) {
            float ry = cy + i * kRowH - dlgScroll_.cur;
            if (ry > cy + vis * kRowH || ry + 38 < cy) continue;
            bool sel = (int)i == dlgSel_;
            r.FillRect(x + pad, ry, inW, 38, 10, A(sel ? kWhite : Color{1, 1, 1, 0.05f}, a));
            float cx = x + pad + 14;
            for (size_t c = 0; c < dlgRows_[i].size(); c++) {
                r.PushClip(cx, ry, cw[c] - 8, 38);
                r.Text(dlgRows_[i][c], cx, ry + 19, 19, A(sel ? kBlack : kWhite, a));
                r.PopClip();
                cx += cw[c];
            }
            AddHit(ID_DLG_ITEM + (int)i, {x + pad, ry, inW, 38});
        }
        r.PopClip();
    }
    float by = y + H - 76 + 14, bw = dlgB2_.empty() ? W - 2 * pad : (W - 2 * pad - 12) / 2;
    DrawButton(r, ID_DLG_B1, {x + pad, by, bw, 48}, dlgB1_, true, a);
    if (!dlgB2_.empty()) DrawButton(r, ID_DLG_B2, {x + pad + bw + 12, by, bw, 48}, dlgB2_, false, a);
}

}  // namespace flowui
