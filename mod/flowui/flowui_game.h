// C interface the game calls (the only header the game side needs). GL context must be current for Init/Render.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
enum { FLOWUI_KEY_BACKSPACE, FLOWUI_KEY_DELETE, FLOWUI_KEY_LEFT, FLOWUI_KEY_RIGHT, FLOWUI_KEY_HOME, FLOWUI_KEY_END, FLOWUI_KEY_ENTER, FLOWUI_KEY_ESCAPE, FLOWUI_KEY_TAB };
int  FlowUI_MakeDirs(const char *path);             // mkdir -p; 1 on success
void FlowUI_Init(const char *cfgPath);              // loads font, background, settings; call once after GL is ready
void FlowUI_Shutdown(void);
void FlowUI_RenderFrame(int pxW, int pxH);          // clears the screen, then Render (standalone launcher loop)
void FlowUI_SetKeyboardLift(int on);                // 1 on phones: raise the focused field above the on-screen keyboard
void FlowUI_Render(int pxW, int pxH);               // advances animations and draws; call once per frame at the end of the frame
int  FlowUI_Pointer(int action, float x, float y);  // action 0 down, 1 move, 2 up (pixels); returns 1 when the UI consumed it
void FlowUI_TextInput(const char *utf8);
void FlowUI_Key(int key);                           // flowui::Key value
int  FlowUI_Active(void);                           // 1 while the launcher or a dialog owns the screen and input
int  FlowUI_WantsKeyboard(void);                    // 1 when a text field is focused (show the OS keyboard)
int  FlowUI_TakeLaunch(int *online, char *name, int nameLen, char *host, int hostLen, int *port);  // 1 once after PLAY
void FlowUI_Show(int visible);                      // show / hide the launcher
void FlowUI_SetStatus(const char *utf8);            // line under the logo, "" restores the default
void FlowUI_ShowDialog(int id, int style, const char *title, const char *body, const char *btn1, const char *btn2);
int  FlowUI_WantsPointer(float x, float y);         // 1 when a touch at this pixel belongs to the UI (launcher, dialog, chat buttons)
void FlowUI_ChatSetOnline(int on);                  // show the chat lines and the Chat button (in a server)
void FlowUI_ChatAdd(int kind, unsigned rgb, const char *name, const char *utf8);  // kind 0 player chat, 1 server message
int  FlowUI_TakeChatSend(char *utf8, int len);      // 1 once per message the player sent
void FlowUI_CloseDialog(void);                     // closes the open dialog without a result (server sent dialog id -1)
int  FlowUI_ChatOpen(void);                        // PC: the T key; opens the message box, 1 when it opened (in a server, no dialog open)
int  FlowUI_IsReady(void);                          // 1 once FlowUI_Init succeeded
int  FlowUI_TakeDialogResult(int *id, int *button, int *listIndex, char *text, int textLen);  // 1 once after a dialog closes
#ifdef __cplusplus
}
#endif
