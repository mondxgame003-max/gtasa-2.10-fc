// What the Android build's nv_event, nv_util, nv_apk_file, nv_thread, war_gamepad, war_media and ANDPointing/ANDKeyboard
// did, on SDL and the filesystem. Part of OSWrapperLinux.cpp.
#include <SDL.h>
#include <sys/stat.h>
#ifdef GTASA_FLOWUI
#include <string>
#include "flowui_game.h"
#include <set>
#ifdef GTASA_FLOWNET
extern "C" void FlowNetStart(const char *dataDir);  // libflownet.so (mod/flownet)
extern "C" int FlowNetPollDialog(int *id, int *style, char *title, int titleLen, char *body, int bodyLen, char *btn1, int btn1Len, char *btn2, int btn2Len);
extern "C" void FlowNetSendDialogResponse(int id, int button, int listItem, const char *textUtf8);
extern "C" int FlowNetState(void);
extern "C" int FlowNetPollChat(int *kind, unsigned *color, char *name, int nameLen, char *text, int textLen);
extern "C" void FlowNetSendChat(const char *textUtf8);
#endif
#endif

#include "OSWrapper/OS_AND/BUILD/jnilibs/nv_apk_file/nv_apk_file.h"
#include "OSWrapper/OS_AND/BUILD/jnilibs/nv_thread/nv_thread.h"

// The game's data: the extracted APK assets, and the OBBs (port/linux/setup-data.sh). main() changes to its directory
// and this is how it's reached: absolute for NvFOpen, and short, since ZIPFile and NvFOpen copy paths to small buffers
#define DataPath "/proc/self/cwd/"

bool DoInitGraphics = true;
char StorageRootBuffer[512];
char StorageBaseRootBuffer[512];

static SDL_Window *Window;
static SDL_GLContext Context;
static SDL_GameController *Controllers[4];

// Window

bool NVEventEGLInit()
{
    if (Window)
        return true;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    Window = SDL_CreateWindow("gtasa", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, windowSize[0], windowSize[1],
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!Window || !(Context = SDL_GL_CreateContext(Window)))
    {
        fprintf(stderr, "couldn't create the window: %s\n", SDL_GetError());
        exit(1);
    }
    SDL_GL_MakeCurrent(Window, NULL);
    return true;
}

void NVEventEGLMakeCurrent()
{
    SDL_GL_MakeCurrent(Window, Context);
}

void NVEventEGLUnmakeCurrent()
{
    SDL_GL_MakeCurrent(Window, NULL);
}

#ifdef GTASA_FLOWUI
// In-game dialogs (mod/flowui + mod/flownet): the server's dialogs are drawn over the game at the end of every frame, and
// while one is open it owns the touch screen and the keyboard.
static bool FlowGameTried;
static bool FlowGameKeyboard;
static bool FlowGameFingerDown;
static SDL_FingerID FlowGameFinger;
static bool FlowGameSwallowText;   // the text event of the T key that opened the chat
static bool FlowGameMouseDown;
static std::set<SDL_Keycode> FlowGameKeysTaken;  // keys whose press the UI took: their release must not reach the game, any other release must (no stuck keys)

static std::string FlowGameConfigPath()
{
#ifdef __ANDROID__
    const char *ext = SDL_AndroidGetExternalStoragePath();
    return std::string(ext ? ext : ".") + "/assets/SAMP/connect.cfg";
#else
    return "./assets/SAMP/connect.cfg";
#endif
}

static void FlowGameFrame()
{
    bool ready = FlowUI_IsReady() != 0;
#ifdef GTASA_FLOWNET
    const int netState = FlowNetState();
    const bool inServer = netState == 2;
    const bool netRun = netState == 1 || netState == 2;  // PLAY online: connecting or in the server
    if (!ready && !FlowGameTried && netRun)
    {
        FlowGameTried = true;
        FlowUI_Init(FlowGameConfigPath().c_str());
        FlowUI_Show(0);  // a fresh in-game UI starts with the launcher page up: hide it, only the dialogs / chat belong in the game
#ifdef __ANDROID__
        FlowUI_SetKeyboardLift(1);
#endif
        ready = FlowUI_IsReady() != 0;
        fprintf(stderr, "FlowUI: in-game UI %s\n", ready ? "ready" : "failed to start");
    }
    static char title[512], body[13000], b1[192], b2[192];
    int id = 0, style = 0;
    if (FlowNetPollDialog(&id, &style, title, sizeof title, body, sizeof body, b1, sizeof b1, b2, sizeof b2))
    {
        if (!ready && !FlowGameTried)
        {
            FlowGameTried = true;
            FlowUI_Init(FlowGameConfigPath().c_str());
            FlowUI_Show(0);
#ifdef __ANDROID__
            FlowUI_SetKeyboardLift(1);
#endif
            ready = FlowUI_IsReady() != 0;
            fprintf(stderr, "FlowUI: in-game UI %s\n", ready ? "ready" : "failed to start");
        }
        if (ready)
        {
            if (id == -1)
                FlowUI_CloseDialog();
            else
                FlowUI_ShowDialog(id, style, title, body, b1, b2);
        }
    }
#endif
    if (!ready)
        return;
#ifdef GTASA_FLOWNET
    FlowUI_ChatSetOnline(netRun ? 1 : 0);
    {
        // the first lines of the chat while joining (like a SA-MP client)
        static bool saidConnecting, saidJoined;
        if (netRun && !saidConnecting)
        {
            saidConnecting = true;
            FlowUI_ChatAdd(1, 0xFFFFFF, "", "Connecting to SA-MP Server...");
        }
        if (inServer && !saidJoined)
        {
            saidJoined = true;
            FlowUI_ChatAdd(1, 0xFFFFFF, "", "Connected. Joining the game...");
        }
        static char cname[128], ctext[1200];
        int kind = 0;
        unsigned color = 0;
        for (int n = 0; n < 20 && FlowNetPollChat(&kind, &color, cname, sizeof cname, ctext, sizeof ctext); n++)
            if (kind != 2)  // game text is only logged for now
                FlowUI_ChatAdd(kind, color, cname, ctext);
        char out[700];
        while (FlowUI_TakeChatSend(out, sizeof out))
            FlowNetSendChat(out);
    }
#endif
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(Window, &dw, &dh);
    if (dw > 0 && dh > 0)
        FlowUI_Render(dw, dh);
#ifdef GTASA_FLOWNET
    int rid = 0, button = 0, item = -1;
    char text[256];
    if (FlowUI_TakeDialogResult(&rid, &button, &item, text, sizeof text))
        FlowNetSendDialogResponse(rid, button, item, text);
#endif
}

// true when the dialog took the event (the game never sees it)
static bool FlowGameEvent(const SDL_Event &e)
{
    if (!FlowUI_IsReady())
        return false;
    int dw = 0, dh = 0;
    switch (e.type)
    {
    case SDL_FINGERDOWN:
        SDL_GL_GetDrawableSize(Window, &dw, &dh);
        if (FlowGameFingerDown || !FlowUI_WantsPointer(e.tfinger.x * dw, e.tfinger.y * dh))
            return false;
        FlowGameFingerDown = true;
        FlowGameFinger = e.tfinger.fingerId;
        FlowUI_Pointer(0, e.tfinger.x * dw, e.tfinger.y * dh);
        return true;
    case SDL_FINGERMOTION:
    case SDL_FINGERUP:
        if (FlowGameFingerDown && e.tfinger.fingerId == FlowGameFinger)
        {
            SDL_GL_GetDrawableSize(Window, &dw, &dh);
            FlowUI_Pointer(e.type == SDL_FINGERUP ? 2 : 1, e.tfinger.x * dw, e.tfinger.y * dh);
            if (e.type == SDL_FINGERUP)
                FlowGameFingerDown = false;
            return true;
        }
        return false;
    case SDL_TEXTINPUT:
        if (FlowGameSwallowText)
        {
            FlowGameSwallowText = false;
            return true;
        }
        if (!FlowUI_Active())
            return false;
        FlowUI_TextInput(e.text.text);
        return true;
#ifndef GTASA_TOUCH_SCREEN
    // PC: the mouse drives the dialog / the chat box while they are open (the game's cursor lock is released, see UpdateInputMode)
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
    case SDL_MOUSEMOTION:
        if (e.type == SDL_MOUSEBUTTONDOWN ? e.button.which == SDL_TOUCH_MOUSEID : e.type == SDL_MOUSEBUTTONUP ? e.button.which == SDL_TOUCH_MOUSEID : e.motion.which == SDL_TOUCH_MOUSEID)
            return false;
        if (e.type == SDL_MOUSEBUTTONDOWN)
        {
            if (e.button.button != SDL_BUTTON_LEFT || !FlowUI_WantsPointer((float)e.button.x, (float)e.button.y))
                return FlowUI_Active();
            FlowGameMouseDown = true;
            FlowUI_Pointer(0, (float)e.button.x, (float)e.button.y);
            return true;
        }
        if (e.type == SDL_MOUSEBUTTONUP)
        {
            if (!FlowGameMouseDown || e.button.button != SDL_BUTTON_LEFT)
                return FlowUI_Active();
            FlowGameMouseDown = false;
            FlowUI_Pointer(2, (float)e.button.x, (float)e.button.y);
            return true;
        }
        if (FlowGameMouseDown)
        {
            FlowUI_Pointer(1, (float)e.motion.x, (float)e.motion.y);
            return true;
        }
        return FlowUI_Active();
    case SDL_MOUSEWHEEL:
        return FlowUI_Active();
#endif
    case SDL_KEYDOWN:
    case SDL_KEYUP:
#ifndef GTASA_TOUCH_SCREEN
        // T opens the message box (PC); the text event that follows must not type the letter
        if (e.type == SDL_KEYDOWN && !FlowUI_Active() && !e.key.repeat && e.key.keysym.sym == SDLK_t &&
            !(e.key.keysym.mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) && FlowUI_ChatOpen())
        {
            FlowGameSwallowText = true;
            FlowGameKeysTaken.insert(e.key.keysym.sym);
            return true;
        }
#endif
        if (e.type == SDL_KEYUP && FlowGameKeysTaken.erase(e.key.keysym.sym))
        {
            FlowGameSwallowText = false;  // no text event came (text input was off): do not eat the first typed letter
            return true;
        }
        if (!FlowUI_Active())
            return false;
        if (e.type == SDL_KEYDOWN)
            FlowGameKeysTaken.insert(e.key.keysym.sym);
        else
            return false;
        if (e.type == SDL_KEYDOWN)
        {
            switch (e.key.keysym.sym)
            {
            case SDLK_BACKSPACE: FlowUI_Key(FLOWUI_KEY_BACKSPACE); break;
            case SDLK_DELETE: FlowUI_Key(FLOWUI_KEY_DELETE); break;
            case SDLK_LEFT: FlowUI_Key(FLOWUI_KEY_LEFT); break;
            case SDLK_RIGHT: FlowUI_Key(FLOWUI_KEY_RIGHT); break;
            case SDLK_HOME: FlowUI_Key(FLOWUI_KEY_HOME); break;
            case SDLK_END: FlowUI_Key(FLOWUI_KEY_END); break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER: FlowUI_Key(FLOWUI_KEY_ENTER); break;
            case SDLK_ESCAPE: FlowUI_Key(FLOWUI_KEY_ESCAPE); break;
            case SDLK_TAB: FlowUI_Key(FLOWUI_KEY_TAB); break;
            default: break;
            }
        }
        return true;
    default:
        return false;
    }
}

// the on-screen keyboard follows the focused text field of the dialog
static void FlowGameKeyboardUpdate()
{
    bool want = FlowUI_IsReady() && FlowUI_WantsKeyboard();
    if (want != FlowGameKeyboard)
    {
        FlowGameKeyboard = want;
        if (want)
            SDL_StartTextInput();
        else
            SDL_StopTextInput();
    }
}
#endif

void NVEventEGLSwapBuffers()
{
#ifdef GTASA_FLOWUI
    FlowGameFrame();
#endif
    SDL_GL_SwapWindow(Window);
}

extern "C" void *eglGetProcAddress(const char *name)
{
    return SDL_GL_GetProcAddress(name);
}

// Keyboard

static OSKeyboardKey KeyFromScancode(SDL_Scancode code)
{
    if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12)
        return (OSKeyboardKey)(KK_F1 + (code - SDL_SCANCODE_F1));
    if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9)
        return (OSKeyboardKey)(KK_1 + (code - SDL_SCANCODE_1));
    switch (code)
    {
#define KEY(sdl, kk) case SDL_SCANCODE_##sdl: return KK_##kk
    KEY(ESCAPE, ESCAPE); KEY(GRAVE, TILDE); KEY(0, 0); KEY(MINUS, MINUS); KEY(EQUALS, EQUALS);
    KEY(BACKSPACE, BACKSPACE); KEY(TAB, TAB); KEY(Q, Q); KEY(W, W); KEY(E, E); KEY(R, R); KEY(T, T); KEY(Y, Y);
    KEY(U, U); KEY(I, I); KEY(O, O); KEY(P, P); KEY(LEFTBRACKET, LEFTBRACKET); KEY(RIGHTBRACKET, RIGHTBRACKET);
    KEY(BACKSLASH, BACKSLASH); KEY(CAPSLOCK, CAPSLOCK); KEY(A, A); KEY(S, S); KEY(D, D); KEY(F, F); KEY(G, G);
    KEY(H, H); KEY(J, J); KEY(K, K); KEY(L, L); KEY(SEMICOLON, SEMICOLON); KEY(APOSTROPHE, APOSTROPHE);
    KEY(RETURN, ENTER); KEY(LSHIFT, LEFTSHIFT); KEY(Z, Z); KEY(X, X); KEY(C, C); KEY(V, V); KEY(B, B); KEY(N, N);
    KEY(M, M); KEY(COMMA, COMMA); KEY(PERIOD, PERIOD); KEY(SLASH, FORWARDSLASH); KEY(RSHIFT, RIGHTSHIFT);
    KEY(LCTRL, LEFTCONTROL); KEY(LALT, LEFTALT); KEY(SPACE, SPACE); KEY(RALT, RIGHTALT); KEY(RCTRL, RIGHTCONTROL);
    KEY(PRINTSCREEN, PRINTSCREEN); KEY(PAUSE, PAUSE); KEY(INSERT, INSERT); KEY(DELETE, DELETE); KEY(HOME, HOME);
    KEY(END, END); KEY(PAGEUP, PAGEUP); KEY(PAGEDOWN, PAGEDOWN); KEY(UP, ARROWUP); KEY(DOWN, ARROWDOWN);
    KEY(LEFT, ARROWLEFT); KEY(RIGHT, ARROWRIGHT); KEY(KP_DIVIDE, NPDIVIDE); KEY(KP_MULTIPLY, NPMULTIPLY);
    KEY(KP_MINUS, NPMINUS); KEY(KP_7, NP7); KEY(KP_8, NP8); KEY(KP_9, NP9); KEY(KP_PLUS, PLUS); KEY(KP_4, NP4);
    KEY(KP_5, NP5); KEY(KP_6, NP6); KEY(KP_1, NP1); KEY(KP_2, NP2); KEY(KP_3, NP3); KEY(KP_0, NP0);
    KEY(KP_PERIOD, NPPERIOD); KEY(KP_ENTER, ENTER);
#undef KEY
    default:
        return KK_MAX;
    }
}

static void SendKey(const SDL_KeyboardEvent &key)
{
    if (key.repeat)
        return;
    OS_KeyboardEventInfo info;
    info.key = KeyFromScancode(key.keysym.scancode);
    if (info.key == KK_MAX)
        return;
    info.keyChar = key.keysym.sym < 128 ? key.keysym.sym : 0;
    LIB_InputEvent(key.state == SDL_PRESSED ? OSET_KeyboardDown : OSET_KeyboardUp, &info);
}

void OS_KeyboardRequest(int show)
{
}

bool OS_KeyboardIsSoftVisible()
{
    return false;
}

// Pointer: one mouse, reported as such so that CHID::CheckForInputChange takes it for the PC keyboard's

static int MouseX, MouseY;
static volatile bool PointerLocked;
static volatile int LockedMoveX, LockedMoveY;

static void SendMouseMove(int x, int y)
{
    OS_PointerMoveEventInfo info;
    info.deviceId = 0;
    info.lastX = MouseX;
    info.lastY = MouseY;
    info.x = MouseX = x;
    info.y = MouseY = y;
    info.time = OS_TimeAccurate();
    info.force = 0.0f;
    LIB_InputEvent(OSET_PointerMove, &info);
}

static void SendMouseButton(const SDL_MouseButtonEvent &button)
{
    OS_PointerButtonEventInfo info;
    info.deviceId = 0;
    // MouseButtons' order: left, right, middle
    switch (button.button)
    {
    case SDL_BUTTON_LEFT: info.buttonId = 0; break;
    case SDL_BUTTON_RIGHT: info.buttonId = 1; break;
    case SDL_BUTTON_MIDDLE: info.buttonId = 2; break;
    default: return;
    }
    info.x = MouseX;
    info.y = MouseY;
    info.time = OS_TimeAccurate();
    info.force = 0.0f;
    info.state = button.state == SDL_PRESSED ? OSPS_ButtonPressed : OSPS_ButtonReleased;
    LIB_InputEvent(OSET_PointerButton, &info);
}

static void SendMouseWheel(int amount)
{
    OS_PointerWheelInfo info;
    info.deviceId = 0;
    info.time = OS_TimeAccurate();
    info.fWheelDelta = amount;
    LIB_InputEvent(OSET_PointerWheel, &info);
}

#ifdef GTASA_TOUCH_SCREEN
// Touch screen (the Android build): the pointers are fingers, reported as the original ANDPointing.cpp does it,
// and the game stays on its touch input type until a key, a gamepad or the like is used

#define TOUCH_POINTERS 2  // LIB_Pointer* only reads the first two pointers

struct TouchPoint
{
    int x, y;
    OSPointerState state;
};

static TouchPoint TouchPoints[TOUCH_POINTERS] = {{-1, -1, OSPS_ButtonUp}, {-1, -1, OSPS_ButtonUp}};
static bool FingerUsed[TOUCH_POINTERS];
static SDL_FingerID FingerIds[TOUCH_POINTERS];

// actionType: 1 up, 2 down, 3 move, 4 cancel (as NV_MULTITOUCH_*)
static void SendTouch(int actionType, int trackNum, int x, int y)
{
    TouchPoint &point = TouchPoints[trackNum];
    bool sendButton = false;
    switch (actionType)
    {
    case 2:
        point.x = point.y = -1;
        point.state = OSPS_ButtonPressed;
        sendButton = true;
        break;
    case 1:
    case 4:
        point.state = OSPS_ButtonReleased;
        sendButton = true;
        break;
    }

    if (point.x != x || point.y != y)
    {
        OS_PointerMoveEventInfo info;
        info.deviceId = trackNum;
        info.lastX = point.x;
        info.lastY = point.y;
        info.x = x;
        info.y = y;
        info.time = OS_TimeAccurate();
        info.force = 0.0f;
        point.x = x;
        point.y = y;
        LIB_InputEvent(OSET_PointerMove, &info);
    }

    if (sendButton)
    {
        OS_PointerButtonEventInfo info;
        info.deviceId = trackNum;
        info.state = point.state;
        info.buttonId = 0;
        info.x = point.x;
        info.y = point.y;
        info.time = OS_TimeAccurate();
        info.force = 0.0f;
        LIB_InputEvent(OSET_PointerButton, &info);
    }
}

// SDL's fingers (normalised to the window) to the game's two touch slots, in pixels
static void HandleFinger(const SDL_TouchFingerEvent &finger)
{
    int w = windowSize[0], h = windowSize[1];
    SDL_Window *window = SDL_GetWindowFromID(finger.windowID);
    if (!window)
        window = Window;
    if (window)
        SDL_GetWindowSize(window, &w, &h);
    int x = (int)(finger.x * w);
    int y = (int)(finger.y * h);

    int slot = -1;
    for (int i = 0; i < TOUCH_POINTERS; i++)
    {
        if (FingerUsed[i] && FingerIds[i] == finger.fingerId)
            slot = i;
    }

    if (finger.type == SDL_FINGERDOWN)
    {
        if (slot < 0)
        {
            for (int i = 0; i < TOUCH_POINTERS; i++)
            {
                if (!FingerUsed[i])
                {
                    slot = i;
                    break;
                }
            }
            if (slot < 0)
                return;  // a third finger: the game reads two
            FingerUsed[slot] = true;
            FingerIds[slot] = finger.fingerId;
        }
        SendTouch(2, slot, x, y);
    }
    else if (finger.type == SDL_FINGERMOTION)
    {
        if (slot >= 0)
            SendTouch(3, slot, x, y);
    }
    else if (finger.type == SDL_FINGERUP)
    {
        if (slot >= 0)
        {
            SendTouch(1, slot, x, y);
            FingerUsed[slot] = false;
        }
    }
}
#endif

void AND_TouchInitialize()
{
}

int OS_PointerGetNumber()
{
#ifdef GTASA_TOUCH_SCREEN
    return TOUCH_POINTERS;
#else
    return 1;
#endif
}

// CPad calls this every frame, right before taking the pointer's distance to the middle of the screen as the mouse's
// movement: when locked, report what moved since the last call from there
void OS_PointerLock(bool bLock)
{
    PointerLocked = bLock;
    if (bLock)
    {
        int x = __sync_lock_test_and_set(&LockedMoveX, 0);
        int y = __sync_lock_test_and_set(&LockedMoveY, 0);
        SendMouseMove(OS_ScreenGetWidth() / 2 + x, OS_ScreenGetHeight() / 2 + y);
    }
}

OSPointingDevice OS_PointerGetType(int deviceIndex)
{
#ifdef GTASA_TOUCH_SCREEN
    return deviceIndex >= 0 && deviceIndex < TOUCH_POINTERS ? OSPD_TouchScreen : OSPD_Invalid;
#else
    return deviceIndex == 0 ? OSPD_Mouse : OSPD_Invalid;
#endif
}

void AND_KeyboardInitialize()
{
}

void AND_KeyboardEvent(bool pressed, int keyCode, int metaState, bool forceHandle)
{
}

void AND_TouchEvent(int actionType, int trackNum, int x, int y)
{
}

// Gamepads, in the numbering the CHIDJoystick classes use: buttons A B X Y start back L1 R1 up down left right L3 R3,
// and axes (OS_GamepadAxis's 64...) left x, left y, right x, right y, left trigger, right trigger

static void OpenControllers()
{
    for (int i = 0; i < 4; i++)
    {
        if (Controllers[i] && !SDL_GameControllerGetAttached(Controllers[i]))
        {
            SDL_GameControllerClose(Controllers[i]);
            Controllers[i] = NULL;
        }
    }
    for (int joystick = 0; joystick < SDL_NumJoysticks(); joystick++)
    {
        if (!SDL_IsGameController(joystick))
            continue;
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(joystick);
        int slot = -1;
        for (int i = 3; i >= 0; i--)
        {
            if (Controllers[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(Controllers[i])) == id)
            {
                slot = -2;
                break;
            }
            if (!Controllers[i])
                slot = i;
        }
        if (slot >= 0)
            Controllers[slot] = SDL_GameControllerOpen(joystick);
    }
}

int WarGamepad_GetGamepadType(int padId)
{
    return Controllers[padId] ? OSGT_Xbox360 : -1;
}

int WarGamepad_GetGamepadButtons(int padId)
{
    static const SDL_GameControllerButton buttons[] = {
        SDL_CONTROLLER_BUTTON_A,          SDL_CONTROLLER_BUTTON_B,           SDL_CONTROLLER_BUTTON_X,
        SDL_CONTROLLER_BUTTON_Y,          SDL_CONTROLLER_BUTTON_START,       SDL_CONTROLLER_BUTTON_BACK,
        SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_DPAD_UP,
        SDL_CONTROLLER_BUTTON_DPAD_DOWN,  SDL_CONTROLLER_BUTTON_DPAD_LEFT,   SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
        SDL_CONTROLLER_BUTTON_LEFTSTICK,  SDL_CONTROLLER_BUTTON_RIGHTSTICK,
    };
    int mask = 0;
    if (Controllers[padId])
    {
        for (int i = 0; i < 14; i++)
        {
            if (SDL_GameControllerGetButton(Controllers[padId], buttons[i]))
                mask |= 1 << i;
        }
    }
    return mask;
}

float WarGamepad_GetGamepadAxis(int padId, int axisID)
{
    static const SDL_GameControllerAxis axes[] = {
        SDL_CONTROLLER_AXIS_LEFTX,       SDL_CONTROLLER_AXIS_LEFTY,        SDL_CONTROLLER_AXIS_RIGHTX,
        SDL_CONTROLLER_AXIS_RIGHTY,      SDL_CONTROLLER_AXIS_TRIGGERLEFT,  SDL_CONTROLLER_AXIS_TRIGGERRIGHT,
    };
    if (!Controllers[padId] || axisID < 0 || axisID >= 6)
        return 0.0f;
    return SDL_GameControllerGetAxis(Controllers[padId], axes[axisID]) / 32767.0f;
}

void WarGamepad_GetGamepadTrack(int padId, int trackId, int *x, int *y)
{
    *x = *y = 0;
}

// Events: input goes straight to the LIB_ layer; only what ANDMain's ProcessEvents has to act on comes back as NVEvents

static int StartupEvent;

// There's no touch screen: while the game is on its touch input type (at startup, or after a gamepad is unplugged),
// tap a key nothing is mapped to, which CHID::CheckForInputChange takes as the PC keyboard being used
bool LinuxInputIsTouch();

static void UpdateInputMode()
{
#ifdef GTASA_TOUCH_SCREEN
    return;  // a touch screen: the game starts on its touch input type, and keeps it
#endif
    static bool down;
    if (down || LinuxInputIsTouch())
    {
        down = !down;
        OS_KeyboardEventInfo info;
        info.key = KK_PAUSE;
        info.keyChar = 0;
        LIB_InputEvent(down ? OSET_KeyboardDown : OSET_KeyboardUp, &info);
    }

    static bool relative;
#ifdef GTASA_FLOWUI
    const bool lock = PointerLocked && !(FlowUI_IsReady() && FlowUI_Active());  // a dialog / the chat box needs the cursor
#else
    const bool lock = PointerLocked;
#endif
    if (lock != relative)
    {
        relative = lock;
        SDL_SetRelativeMouseMode(relative ? SDL_TRUE : SDL_FALSE);
    }
}

int32_t NVEventGetNextEvent(NVEvent *ev, int waitMSecs)
{
    if (StartupEvent < 2)
    {
        if (StartupEvent++ == 0)
        {
            ev->m_type = NV_EVENT_WINDOW_SIZE;
            ev->m_data.m_size.m_w = windowSize[0];
            ev->m_data.m_size.m_h = windowSize[1];
        }
        else
            ev->m_type = NV_EVENT_RESUME;
        return true;
    }

    UpdateInputMode();
#ifdef GTASA_FLOWUI
    FlowGameKeyboardUpdate();
#endif

    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
#ifdef GTASA_FLOWUI
        if (FlowGameEvent(event))
            continue;
#endif
        switch (event.type)
        {
        case SDL_QUIT:
            ev->m_type = NV_EVENT_QUIT;
            return true;
        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
            {
                ev->m_type = NV_EVENT_WINDOW_SIZE;
                ev->m_data.m_size.m_w = event.window.data1;
                ev->m_data.m_size.m_h = event.window.data2;
                return true;
            }
            break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            SendKey(event.key);
            break;
#ifdef GTASA_TOUCH_SCREEN
        case SDL_FINGERDOWN:
        case SDL_FINGERUP:
        case SDL_FINGERMOTION:
            HandleFinger(event.tfinger);
            break;
        case SDL_MOUSEMOTION:
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
        case SDL_MOUSEWHEEL:
            break;  // SDL makes mouse events of touches too: the game gets the fingers
#else
        case SDL_MOUSEMOTION:
            if (SDL_GetRelativeMouseMode())
            {
                __sync_fetch_and_add(&LockedMoveX, event.motion.xrel);
                __sync_fetch_and_add(&LockedMoveY, event.motion.yrel);
            }
            else
                SendMouseMove(event.motion.x, event.motion.y);
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            SendMouseButton(event.button);
            break;
        case SDL_MOUSEWHEEL:
            SendMouseWheel(event.wheel.y);
            break;
#endif
        case SDL_CONTROLLERDEVICEADDED:
        case SDL_CONTROLLERDEVICEREMOVED:
            OpenControllers();
            break;
        }
    }
    return false;
}

void nv_shader_init()
{
}

void NvUtilInit()
{
}

// Files: the APK's assets as plain files

// assetfile.txt lists the assets: the game asks for them in any case, as on Android (nv_apk_file's FindFileName),
// and without their folder ("AMERICAN.GXT" is Text/american.gxt)
static OSArray<char *> AssetNames;

static void LoadAssetNames()
{
    FILE *list = fopen("assets/assetfile.txt", "rb");
    if (!list)
        return;
    char line[512];
    while (fgets(line, sizeof(line), list))
    {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0])
            AssetNames.Add(strdup(line));
    }
    fclose(list);
}

static const char *FindAsset(const char *path)
{
    for (unsigned int i = 0; i < AssetNames.n(); i++)
    {
        if (!strcasecmp(path, AssetNames[i]))
            return AssetNames[i];
    }
    for (unsigned int i = 0; i < AssetNames.n(); i++)
    {
        const char *name = strrchr(AssetNames[i], '/');
        if (name && !strcasecmp(path, name + 1))
            return AssetNames[i];
    }
    return path;
}

NvAPKFile *NvAPKOpen(const char *path)
{
    char normal[512];
    snprintf(normal, sizeof(normal), "%s", path);
    for (char *c = normal; *c; c++)
    {
        if (*c == '\\')
            *c = '/';
    }
    const char *name = normal[0] == '.' && normal[1] == '/' ? normal + 2 : normal;
    char full[1024];
    snprintf(full, sizeof(full), DataPath "assets/%s", FindAsset(name));
    return (NvAPKFile *)fopen(full, "rb");
}

void NvAPKClose(NvAPKFile *file)
{
    fclose((FILE *)file);
}

int NvAPKGetc(NvAPKFile *stream)
{
    return fgetc((FILE *)stream);
}

char *NvAPKGets(char *s, int size, NvAPKFile *stream)
{
    return fgets(s, size, (FILE *)stream);
}

size_t NvAPKSize(NvAPKFile *stream)
{
    FILE *file = (FILE *)stream;
    long position = ftell(file);
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, position, SEEK_SET);
    return size;
}

long int NvAPKSeek(NvAPKFile *stream, long int offset, int type)
{
    return fseek((FILE *)stream, offset, type);
}

long int NvAPKTell(NvAPKFile *stream)
{
    return ftell((FILE *)stream);
}

size_t NvAPKRead(void *ptr, size_t size, size_t nmemb, NvAPKFile *stream)
{
    return fread(ptr, size, nmemb, (FILE *)stream);
}

int NvAPKEOF(NvAPKFile *stream)
{
    return feof((FILE *)stream);
}

int AND_FileDelete(const char *filename)
{
    return remove(filename) == 0;
}

int AND_FileRename(const char *oldFilename, const char *newFilename, int overWrite)
{
    if (!overWrite && access(newFilename, F_OK) == 0)
        return 0;
    return rename(oldFilename, newFilename) == 0;
}

char *AND_FileGetArchiveName(OSFileArchive type)
{
    char *name = (char *)malloc(1024);
    switch (type)
    {
    case OSFA_DataMain:
        strcpy(name, DataPath "main.obb");
        break;
    case OSFA_DataPatch:
        strcpy(name, DataPath "patch.obb");
        break;
    default:
        name[0] = 0;
        break;
    }
    return name;
}

// Threads: no JNI to attach to

int NVThreadSpawnJNIThread(pthread_t *thread, const pthread_attr_t *attr, const char *name,
                           void *(*start_routine)(void *), void *arg)
{
    return pthread_create(thread, attr, start_routine, arg);
}

// Device

int AND_DeviceType()
{
    // a tablet (bit 0), several cores (bit 1), memory in the upper bits: well above isLowMemoryDevice's threshold
    return (4096 << 6) | 2 | 1;
}

int AND_GetDeviceInfo(int index)
{
    return 0;
}

const char *AND_GetAndroidBuildinfo(int index)
{
    return "Linux";
}

const char *AND_GetDeviceID()
{
    return "linux";
}

const char *AND_GetAppId()
{
    return "gtasa-linux";
}

bool AND_DeviceIsTV()
{
    return false;
}

int AND_DeviceLocale()
{
    return 0;
}

int AND_GetSpecialBuildType()
{
    return 0;
}

void AND_ScreenSetWakeLock(bool enabled)
{
    if (enabled)
        SDL_DisableScreenSaver();
    else
        SDL_EnableScreenSaver();
}

void nvGetSystemCapabilities(NvSysCaps *syscaps, bool getGLESFeatures)
{
    memset(syscaps, 0, sizeof(*syscaps));
    syscaps->cpu_num_cores = SDL_GetCPUCount();
    syscaps->mem_total_mb = SDL_GetSystemRAM();
}

#ifdef GTASA_FLOWUI
// The launcher polls SDL events itself, so the window-size event the game waits for is gone by the time the game starts.
// The game's startup event reads windowSize[], so give it the real drawable size (else it renders in a 1280x720 corner).
static void FlowUIPublishWindowSize()
{
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(Window, &dw, &dh);
    if (dw > 0 && dh > 0)
    {
        windowSize[0] = dw;
        windowSize[1] = dh;
    }
    fprintf(stderr, "FlowUI: window size for the game %dx%d\n", windowSize[0], windowSize[1]);
}

// The launcher (mod/flowui): runs on this thread before the game starts, until PLAY. It shares the window and GL context
// the game uses afterwards. connect.cfg lives in <app files>/assets/SAMP/ (libflownet reads it, so online starts it after).
static void RunFlowLauncher()
{
#ifdef __ANDROID__
    const char *ext = SDL_AndroidGetExternalStoragePath();
    std::string dir = std::string(ext ? ext : ".") + "/assets/SAMP";
#else
    std::string dir = "./assets/SAMP";  // main() has already changed into the game data folder
#endif
    fprintf(stderr, "FlowUI: launcher starting, config dir %s\n", dir.c_str());
    NVEventEGLInit();
    SDL_GL_MakeCurrent(Window, Context);
    bool vsync = SDL_GL_SetSwapInterval(1) == 0;
    FlowUI_MakeDirs(dir.c_str());
    FlowUI_Init((dir + "/connect.cfg").c_str());
#ifdef __ANDROID__
    FlowUI_SetKeyboardLift(1);
#endif
    FlowUI_Show(1);
    if (!FlowUI_Active())  // font / shader setup failed (see the FlowUI lines above): start the game without the launcher
    {
        fprintf(stderr, "FlowUI: not active, skipping the launcher\n");
        FlowUIPublishWindowSize();
        SDL_GL_MakeCurrent(Window, NULL);
        return;
    }
    fprintf(stderr, "FlowUI: launcher shown\n");

    bool keyboard = false, launched = false, online = false, fingerDown = false;
    SDL_FingerID finger = 0;
    int frames = 0;
    while (!launched || frames < 24)  // after PLAY a short fade-out
    {
        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            int ww = 1, wh = 1, dw = 1, dh = 1;
            SDL_GetWindowSize(Window, &ww, &wh);
            SDL_GL_GetDrawableSize(Window, &dw, &dh);
            float sx = (float)dw / (ww ? ww : 1), sy = (float)dh / (wh ? wh : 1);
            switch (e.type)
            {
            case SDL_QUIT:
                FlowUI_Shutdown();
                SDL_Quit();
                exit(0);
#ifdef GTASA_TOUCH_SCREEN
            case SDL_FINGERDOWN:
                if (!fingerDown) { fingerDown = true; finger = e.tfinger.fingerId; FlowUI_Pointer(0, e.tfinger.x * dw, e.tfinger.y * dh); }
                break;
            case SDL_FINGERMOTION:
                if (fingerDown && e.tfinger.fingerId == finger) FlowUI_Pointer(1, e.tfinger.x * dw, e.tfinger.y * dh);
                break;
            case SDL_FINGERUP:
                if (fingerDown && e.tfinger.fingerId == finger) { fingerDown = false; FlowUI_Pointer(2, e.tfinger.x * dw, e.tfinger.y * dh); }
                break;
#else
            case SDL_MOUSEBUTTONDOWN:
                if (e.button.button == SDL_BUTTON_LEFT) { fingerDown = true; FlowUI_Pointer(0, e.button.x * sx, e.button.y * sy); }
                break;
            case SDL_MOUSEMOTION:
                if (fingerDown) FlowUI_Pointer(1, e.motion.x * sx, e.motion.y * sy);
                break;
            case SDL_MOUSEBUTTONUP:
                if (e.button.button == SDL_BUTTON_LEFT && fingerDown) { fingerDown = false; FlowUI_Pointer(2, e.button.x * sx, e.button.y * sy); }
                break;
#endif
            case SDL_TEXTINPUT:
                FlowUI_TextInput(e.text.text);
                break;
            case SDL_KEYDOWN:
                switch (e.key.keysym.sym)
                {
                case SDLK_BACKSPACE: FlowUI_Key(FLOWUI_KEY_BACKSPACE); break;
                case SDLK_DELETE: FlowUI_Key(FLOWUI_KEY_DELETE); break;
                case SDLK_LEFT: FlowUI_Key(FLOWUI_KEY_LEFT); break;
                case SDLK_RIGHT: FlowUI_Key(FLOWUI_KEY_RIGHT); break;
                case SDLK_HOME: FlowUI_Key(FLOWUI_KEY_HOME); break;
                case SDLK_END: FlowUI_Key(FLOWUI_KEY_END); break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER: FlowUI_Key(FLOWUI_KEY_ENTER); break;
                case SDLK_AC_BACK:
                case SDLK_ESCAPE: FlowUI_Key(FLOWUI_KEY_ESCAPE); break;
                case SDLK_TAB: FlowUI_Key(FLOWUI_KEY_TAB); break;
                default: break;
                }
                break;
            default:
                break;
            }
        }
        bool want = FlowUI_WantsKeyboard() != 0;
        if (want != keyboard)
        {
            keyboard = want;
            if (want) SDL_StartTextInput(); else SDL_StopTextInput();
        }
        int dw = 1, dh = 1;
        SDL_GL_GetDrawableSize(Window, &dw, &dh);
        FlowUI_RenderFrame(dw, dh);
        SDL_GL_SwapWindow(Window);
        if (!vsync) SDL_Delay(8);

        int port = 0;
        char name[64], host[128];
        int on = 0;
        if (!launched && FlowUI_TakeLaunch(&on, name, sizeof name, host, sizeof host, &port))
        {
            launched = true;
            online = on != 0;
        }
        if (launched) frames++;
    }
    fprintf(stderr, "FlowUI: PLAY pressed (%s)\n", online ? "online" : "offline");
    if (keyboard) SDL_StopTextInput();
    FlowUI_Shutdown();
    FlowUIPublishWindowSize();
    SDL_GL_MakeCurrent(Window, NULL);
#ifdef GTASA_FLOWNET
    if (online)
        FlowNetStart(dir.c_str());  // reads the server just chosen in connect.cfg
#endif
}
#endif

// main

int main(int argc, char **argv)
{
    const char *home = getenv("XDG_DATA_HOME");
    const char *root = getenv("GTASA_DATA");
    if (chdir(root ? root : "gamedata") != 0)
    {
        fprintf(stderr, "no game data in %s: see port/linux/README.md\n", root ? root : "gamedata");
        return 1;
    }
    if (home)
        snprintf(StorageRootBuffer, sizeof(StorageRootBuffer), "%s/gtasa/", home);
    else
        snprintf(StorageRootBuffer, sizeof(StorageRootBuffer), "%s/.local/share/gtasa/", getenv("HOME"));
    // NvFOpen puts this in front of absolute paths (the archives'), which were relative to it on Android
    StorageBaseRootBuffer[0] = 0;
    mkdir(StorageRootBuffer, 0755);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0)
    {
        fprintf(stderr, "couldn't initialise SDL: %s\n", SDL_GetError());
        return 1;
    }
    OpenControllers();
    LoadAssetNames();
    windowSize[0] = 1280;
    windowSize[1] = 720;
#ifdef GTASA_FLOWUI
    RunFlowLauncher();
#endif

    NVEventAppMain(1, argv);

    SDL_Quit();
    return 0;
}
