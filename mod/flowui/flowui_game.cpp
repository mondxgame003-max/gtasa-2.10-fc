#include "flowui_game.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sys/stat.h>
#ifdef __APPLE__
#include <OpenGLES/ES2/gl.h>
#else
#include <GLES2/gl2.h>
#endif
#include "flow_assets.h"
#include "flowui.h"
#include "flowui_chat.h"
#include "flowui_gles2.h"
#include "flowui_query.h"
#include "flowui_text.h"
#include "png_mini.h"

namespace {
struct Ctx {
    flowui::Font font;
    flowui::GLES2Renderer renderer;
    flowui::App app;
    flowui::ServerQuery query;
    flowui::ChatPanel chat;
    bool hasChat = false;
    std::string chatText;
    bool ready = false, hasLaunch = false, hasDialog = false;
    flowui::LaunchRequest launch;
    int dlgId = 0, dlgButton = 0, dlgIndex = -1;
    std::string dlgText;
    int pxW = 1, pxH = 1;
    std::chrono::steady_clock::time_point last;
};
Ctx *g = nullptr;
std::recursive_mutex gMu;  // the game feeds input from its event thread, the frame hook renders on the GL thread
#define FLOCK std::lock_guard<std::recursive_mutex> lk_(gMu)
void Copy(const std::string &s, char *dst, int n) { if (dst && n > 0) { strncpy(dst, s.c_str(), n - 1); dst[n - 1] = 0; } }
}  // namespace

extern "C" {

int FlowUI_MakeDirs(const char *path) {
    std::string p(path ? path : ""), cur;
    for (size_t i = 0; i <= p.size(); i++) {
        if (i == p.size() || p[i] == '/') { if (!cur.empty()) mkdir(cur.c_str(), 0755); }
        if (i < p.size()) cur += p[i];
    }
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

void FlowUI_Init(const char *cfgPath) {
    FLOCK;
    if (g) return;
    g = new Ctx;
    if (!g->font.Load(flowui::kFontData)) { fprintf(stderr, "FlowUI: font load failed\n"); return; }
    if (!g->renderer.Init(&g->font)) { fprintf(stderr, "FlowUI: GL setup failed\n"); return; }
    int w, h; std::vector<unsigned char> px;
    if (flowui::DecodePng(flowui::kBgPng, flowui::kBgPngSize, w, h, px)) g->app.SetBackground(g->renderer.CreateTexture(px.data(), w, h));
    if (cfgPath) g->app.SetConfigPath(cfgPath);
    g->app.Load();
    g->app.onQuery = [](const std::string &host, int port) { g->query.Start(host, port); };
    g->app.onPlay = [](const flowui::LaunchRequest &r) {
        g->launch = r; g->hasLaunch = true;
        if (!r.online) g->app.ShowLauncher(false);   // offline: straight into the game; online waits for the host (FlowUI_Show)
        else g->app.SetStatus(g->app.settings.lang == "en" ? "Connecting..." : "กำลังเชื่อมต่อ...");
    };
    g->app.onDialog = [](int id, int button, int index, const std::string &text) {
        g->dlgId = id; g->dlgButton = button; g->dlgIndex = index; g->dlgText = text; g->hasDialog = true;
    };
    g->chat.onSend = [](const std::string &t) { g->chatText = t; g->hasChat = true; };
    g->last = std::chrono::steady_clock::now();
    g->ready = true;
}

void FlowUI_Shutdown(void) { FLOCK; if (g) { g->renderer.Shutdown(); delete g; g = nullptr; } }

void FlowUI_Render(int pxW, int pxH) {
    FLOCK;
    if (!g || !g->ready) return;
    bool appVis = g->app.LauncherVisible() || g->app.DialogActive() || g->app.IsAnimating(), chatVis = g->chat.Visible();
    if (!appVis && !chatVis) return;
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - g->last).count();
    g->last = now;
    g->pxW = pxW; g->pxH = pxH;
    g->app.Resize(pxW, pxH);
    g->app.SetServerInfo(g->query.Get());
    g->app.Update(dt);
    g->chat.Resize(pxW, pxH);
    g->chat.SetThai(g->app.settings.lang != "en");
    g->chat.Update(dt);
    g->renderer.SetTarget(pxW, pxH);
    g->renderer.BeginFrame();
    if (chatVis) g->chat.Draw(g->renderer);
    g->app.Draw(g->renderer);
    g->renderer.EndFrame();
}

void FlowUI_RenderFrame(int pxW, int pxH) {
    glViewport(0, 0, pxW, pxH);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    FlowUI_Render(pxW, pxH);
}
void FlowUI_SetKeyboardLift(int on) { FLOCK; if (g && g->ready) g->app.SetKeyboardLift(on != 0); }

int FlowUI_Pointer(int action, float x, float y) {
    FLOCK;
    if (!g || !g->ready) return 0;
    if (g->app.LauncherVisible() || g->app.DialogActive()) {
        if (action == 0) g->app.PointerDown(x, y); else if (action == 1) g->app.PointerMove(x, y); else g->app.PointerUp(x, y);
        return 1;
    }
    return g->chat.Pointer(action, x, y) ? 1 : 0;
}
int FlowUI_WantsPointer(float x, float y) {
    FLOCK;
    if (!g || !g->ready) return 0;
    return g->app.LauncherVisible() || g->app.DialogActive() || g->chat.HitTest(x, y);
}
void FlowUI_TextInput(const char *u) { FLOCK; if (!g || !g->ready) return; if (g->app.LauncherVisible() || g->app.DialogActive()) g->app.TextInput(u); else g->chat.TextInput(u); }
void FlowUI_Key(int k) { FLOCK; if (!g || !g->ready) return; if (g->app.LauncherVisible() || g->app.DialogActive()) g->app.KeyDown((flowui::Key)k); else g->chat.KeyDown((flowui::Key)k); }
int FlowUI_Active(void) { FLOCK; return g && g->ready && (g->app.LauncherVisible() || g->app.DialogActive() || g->chat.InputOpen()); }
int FlowUI_ChatOpen(void) { FLOCK; if (!g || !g->ready || !g->chat.Online() || g->chat.InputOpen() || g->app.LauncherVisible() || g->app.DialogActive()) return 0; g->chat.Open(); return 1; }
int FlowUI_WantsKeyboard(void) { FLOCK; return g && g->ready && (g->app.WantsKeyboard() || g->chat.InputOpen()); }

int FlowUI_TakeLaunch(int *online, char *name, int nameLen, char *host, int hostLen, int *port) {
    FLOCK;
    if (!g || !g->hasLaunch) return 0;
    g->hasLaunch = false;
    if (online) *online = g->launch.online ? 1 : 0;
    Copy(g->launch.name, name, nameLen); Copy(g->launch.host, host, hostLen);
    if (port) *port = g->launch.port;
    return 1;
}
void FlowUI_Show(int v) { FLOCK; if (g && g->ready) { g->app.ShowLauncher(v != 0); if (v) g->app.SetStatus(""); } }
void FlowUI_SetStatus(const char *s) { FLOCK; if (g && g->ready) g->app.SetStatus(s ? s : ""); }
void FlowUI_ShowDialog(int id, int style, const char *t, const char *b, const char *b1, const char *b2) {
    FLOCK;
    if (g && g->ready) g->app.ShowDialog(id, (flowui::DialogStyle)style, t ? t : "", b ? b : "", b1 ? b1 : "", b2 ? b2 : "");
}
void FlowUI_ChatSetOnline(int on) { FLOCK; if (g && g->ready) g->chat.SetOnline(on != 0); }
void FlowUI_ChatAdd(int kind, unsigned rgb, const char *name, const char *text) { FLOCK; if (g && g->ready) g->chat.Add(kind, rgb, name ? name : "", text ? text : ""); }
int FlowUI_TakeChatSend(char *text, int textLen) {
    FLOCK;
    if (!g || !g->hasChat) return 0;
    g->hasChat = false;
    Copy(g->chatText, text, textLen);
    return 1;
}
void FlowUI_CloseDialog(void) { FLOCK; if (g && g->ready) g->app.CloseDialog(); }
int FlowUI_IsReady(void) { FLOCK; return g && g->ready; }

int FlowUI_TakeDialogResult(int *id, int *button, int *listIndex, char *text, int textLen) {
    FLOCK;
    if (!g || !g->hasDialog) return 0;
    g->hasDialog = false;
    if (id) *id = g->dlgId;
    if (button) *button = g->dlgButton;
    if (listIndex) *listIndex = g->dlgIndex;
    Copy(g->dlgText, text, textLen);
    return 1;
}

}  // extern "C"
