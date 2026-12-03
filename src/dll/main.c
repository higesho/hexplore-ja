/* Hexplore 日本語化 dsound.dll：読み込まれたら原作の文字まわりの関数を差し替える */
#include "hxjp.h"

void proxy_init(void);
HMODULE g_self;

/* addr の先頭 n バイトを fn への jmp にする。tramp には元の処理を呼ぶ入口を返す */
void hook_jmp(DWORD addr, void *fn, int n, void **tramp)
{
    BYTE *p = (BYTE *)addr;
    DWORD old;
    if (tramp) {
        BYTE *t = (BYTE *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        memcpy(t, p, n);
        t[n] = 0xE9;
        *(DWORD *)(t + n + 1) = (DWORD)(p + n) - (DWORD)(t + n + 5);
        *tramp = t;
    }
    VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9;
    *(DWORD *)(p + 1) = (DWORD)fn - (DWORD)(p + 5);
    for (int i = 5; i < n; i++) p[i] = 0x90;
    VirtualProtect(p, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, n);
}

/* 差し替える場所の元のバイト（違う版の exe なら何もしない） */
static const struct { DWORD addr; BYTE b[8]; int n; } checks[] = {
    { 0x4160a0, {0x53,0x56,0x8B,0x74,0x24,0x0C}, 6 },             /* 文字列表の取り出し */
    { 0x4164c0, {0x83,0xEC,0x10,0x53,0x56,0x8B,0x74,0x24}, 8 },   /* 文字列の描画 */
    { 0x416670, {0x8B,0x54,0x24,0x0C,0x53,0x56}, 6 },             /* 幅と高さ */
    { 0x416160, {0x8B,0x44,0x24,0x04,0x83,0xEC,0x18}, 7 },        /* 折り返し */
    { 0x416710, {0x81,0xEC,0xE0,0x00,0x00,0x00}, 6 },             /* 画面の転送 */
    { 0x41e4d0, {0x8B,0x44,0x24,0x04,0x83,0xEC,0x44}, 7 },        /* 字の画像の転送 */
    { 0x426590, {0x56,0xA1,0xA8,0x5F,0x4E,0x00}, 6 },             /* 1 フレームの処理 */
};

typedef int (__cdecl *getstr_t)(void *t, unsigned id, StrOut *o);
static getstr_t o_getstr;

static int __cdecl my_getstr(void *t, unsigned id, StrOut *o)
{
    int r = o_getstr(t, id, o);
    /* 0x574a18 = Gbtxt.st1 の表 */
    if (o && o->str && t == *(void **)0x574a18) {
#ifdef HXJP_TEST
        test_log_str(id);
#endif
        o->str = text_get(id, o->str);
    }
    return r;
}

#ifdef HXJP_TEST
/* 1 フレームの処理の先頭：前のフレームが描き終わっているので、裏の描画面をロックして命令を処理する */
typedef int (__cdecl *frame_t)(void);
static frame_t o_frame;
static int __cdecl my_frame(void)
{
    BYTE *buf = ((BYTE *(__cdecl *)(void))0x416850)();
    test_frame(buf);
    if (buf) ((void (__cdecl *)(void))0x4168b0)();
    return o_frame();
}
#endif

static int exe_ok(void)
{
    char path[MAX_PATH], *b;
    GetModuleFileNameA(NULL, path, MAX_PATH);
    b = strrchr(path, '\\');
    if (!b || lstrcmpiA(b + 1, "hexplore.exe") != 0) return 0;
    for (int i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        if (IsBadReadPtr((void *)checks[i].addr, checks[i].n)) return 0;
        if (memcmp((void *)checks[i].addr, checks[i].b, checks[i].n) != 0) return 0;
    }
    return 1;
}

static void install(void)
{
    DWORD size;
    const BYTE *d;
    if (!exe_ok()) return;
    d = data_get(&size);
    if (!d || !text_init() || !font_init(d, size)) return;
    hook_jmp(0x4160a0, my_getstr, 6, (void **)&o_getstr);
    hook_jmp(0x4164c0, my_draw, 5, NULL);
    hook_jmp(0x416670, my_measure, 5, NULL);
    hook_jmp(0x416160, my_wrap, 5, NULL);
#ifdef HXJP_TEST
    hook_jmp(0x426590, my_frame, 6, (void **)&o_frame);
    test_init();
#endif
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID p)
{
    if (r == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        proxy_init();
        install();
    }
    return TRUE;
}
