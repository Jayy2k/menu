// libSceImeDialog keyboard. Functions resolved at runtime with sceKernelDlsym;
// only struct/enum definitions come from <orbis/ImeDialog.h>. If that header is
// missing, this compiles to a stub.
#include "keyboard.h"

#if __has_include(<orbis/ImeDialog.h>)
#include <orbis/libkernel.h>
#include <orbis/ImeDialog.h>
#include <string.h>

typedef int  (*ImeInitFn)(const OrbisImeDialogSetting*, void*);
typedef int  (*ImeStatusFn)();
typedef int  (*ImeResultFn)(OrbisDialogResult*);
typedef int  (*ImeTermFn)();
typedef int  (*GetUserFn)(int*);

static ImeInitFn   s_init;
static ImeStatusFn s_status;
static ImeResultFn s_result;
static ImeTermFn   s_term;
static GetUserFn   s_getUser;
static bool        s_resolved = false;

static const int kMaxText = 128;
static uint16_t g_in[kMaxText + 2];
static uint16_t g_title[64];
static bool     g_open = false;
static void   (*g_cb)(const char*) = nullptr;

static void* Sym(int mod, const char* name)
{
    void* p = nullptr;
    return sceKernelDlsym(mod, name, &p) == 0 ? p : nullptr;
}

static bool Resolve()
{
    if (s_resolved) return s_init != nullptr;
    s_resolved = true;

    int ime  = sceKernelLoadStartModule("libSceImeDialog.sprx", 0, nullptr, 0, nullptr, nullptr);
    int user = sceKernelLoadStartModule("libSceUserService.sprx", 0, nullptr, 0, nullptr, nullptr);
    if (ime < 0 || user < 0) return false;

    s_init    = (ImeInitFn)  Sym(ime, "sceImeDialogInit");
    s_status  = (ImeStatusFn)Sym(ime, "sceImeDialogGetStatus");
    s_result  = (ImeResultFn)Sym(ime, "sceImeDialogGetResult");
    s_term    = (ImeTermFn)  Sym(ime, "sceImeDialogTerm");
    s_getUser = (GetUserFn)  Sym(user, "sceUserServiceGetInitialUser");

    if (!s_init || !s_status || !s_result || !s_term || !s_getUser)
        s_init = nullptr;
    return s_init != nullptr;
}

static void ToUtf16(const char* s, uint16_t* dst, int cap)
{
    int i = 0;
    for (; s && s[i] && i < cap - 1; i++) dst[i] = (uint8_t)s[i];
    dst[i] = 0;
}

static void ToUtf8(const uint16_t* s, char* out, int cap)
{
    int o = 0;
    for (int i = 0; s[i] && o < cap - 4; i++) {
        uint16_t c = s[i];
        if (c < 0x80) out[o++] = (char)c;
        else if (c < 0x800) { out[o++] = (char)(0xC0 | (c >> 6)); out[o++] = (char)(0x80 | (c & 0x3F)); }
        else { out[o++] = (char)(0xE0 | (c >> 12)); out[o++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[o++] = (char)(0x80 | (c & 0x3F)); }
    }
    out[o] = 0;
}

bool Keyboard_Open(const char* title, const char* initial, void (*onDone)(const char*))
{
    if (g_open || !Resolve()) return false;

    int user = -1;
    if (s_getUser(&user) != 0) return false;

    memset(g_in, 0, sizeof(g_in));
    ToUtf16(initial ? initial : "", g_in, kMaxText + 1);
    ToUtf16(title ? title : "Enter text", g_title, 64);

    OrbisImeDialogSetting st;
    memset(&st, 0, sizeof(st));
    st.userId              = (uint32_t)user;
    st.type                = ORBIS_TYPE_DEFAULT;
    st.supportedLanguages  = 0;
    st.enterLabel          = ORBIS_BUTTON_LABEL_DEFAULT;
    st.maxTextLength       = kMaxText;
    st.inputTextBuffer     = (wchar_t*)(void*)g_in;
    st.posx                = 960.0f;
    st.posy                = 540.0f;
    st.horizontalAlignment = ORBIS_H_CENTER;
    st.verticalAlignment   = ORBIS_V_CENTER;
    st.title               = (const wchar_t*)(const void*)g_title;

    if (s_init(&st, nullptr) < 0) return false;

    g_cb = onDone;
    g_open = true;
    return true;
}

bool Keyboard_IsOpen() { return g_open; }

void Keyboard_Poll()
{
    if (!g_open) return;
    if (s_status() != ORBIS_DIALOG_STATUS_STOPPED) return;

    OrbisDialogResult r;
    memset(&r, 0, sizeof(r));
    s_result(&r);
    s_term();
    g_open = false;

    if (r.endstatus == ORBIS_DIALOG_OK && g_cb) {
        char utf8[kMaxText * 3 + 4];
        ToUtf8(g_in, utf8, sizeof(utf8));
        g_cb(utf8);
    }
}

#else
bool Keyboard_Open(const char*, const char*, void (*)(const char*)) { return false; }
bool Keyboard_IsOpen() { return false; }
void Keyboard_Poll() {}
#endif
