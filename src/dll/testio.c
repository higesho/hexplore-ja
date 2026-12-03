/* 試験用（HXJP_TEST のときだけ入る）：画面の書き出し、入力の注入、表示した文字列の記録
   命令は環境変数 HXJP_DIR のフォルダの cmd.txt に書く（1 行 1 命令。読んだら消す）。
     key VK          キーを押して放す
     click X Y [r]   640x480 の座標でクリック（r で右）
     move X Y        マウスを動かす
     shot NAME       NAME.bmp に画面を書き出す
     ids             表示した文字列の ID を ids.txt に書き出す */
#include "hxjp.h"
#include <stdio.h>

typedef LRESULT (CALLBACK *wndproc_t)(HWND, UINT, WPARAM, LPARAM);
#define WNDPROC_GAME ((wndproc_t)0x4060b0)
#define HWND_GAME (*(HWND *)0x5730e0)
#define ACTIVE (*(int *)0x5730dc)
#define PALETTE ((PALETTEENTRY *)0x5730f0)

static char g_dir[MAX_PATH];
static POINT g_mouse = { 320, 240 };
static int g_have_mouse;
static BYTE g_seen[65536 / 8];  /* ID ごとに表示したかどうか（ID は 65535 まで） */
static int g_titled;
static WPARAM g_btn;   /* down で押したままのボタン（MK_*） */

/* 遅らせて送る入力 */
typedef struct { int delay; UINT msg; WPARAM wp; LPARAM lp; } Ev;
static Ev g_q[64];
static int g_nq;

static BOOL (WINAPI *o_GetCursorPos)(LPPOINT);
static BOOL WINAPI my_GetCursorPos(LPPOINT p)
{
    if (g_have_mouse) {
        /* 画面の座標で返す（ゲームは ScreenToClient しない） */
        *p = g_mouse;
        return TRUE;
    }
    return o_GetCursorPos(p);
}

void test_log_str(unsigned id)
{
    if (id < 65536) g_seen[id >> 3] |= 1 << (id & 7);
}

/* 動画の再生中は画面の転送を通らないので、SmackWait で命令を処理する。待たずに進める（試験を速くする） */
static DWORD (WINAPI *o_SmackWait)(void *);
static DWORD WINAPI my_SmackWait(void *s)
{
    test_frame(NULL);
    return 0;
}

static void set_iat(DWORD addr, void *fn, void **orig)
{
    DWORD old;
    VirtualProtect((void *)addr, 4, PAGE_READWRITE, &old);
    *orig = (void *)*(DWORD *)addr;
    *(DWORD *)addr = (DWORD)fn;
    VirtualProtect((void *)addr, 4, old, &old);
}

static LONG CALLBACK on_exc(EXCEPTION_POINTERS *e)
{
    DWORD c = e->ExceptionRecord->ExceptionCode;
    if (c == EXCEPTION_ACCESS_VIOLATION || c == EXCEPTION_ILLEGAL_INSTRUCTION || c == EXCEPTION_INT_DIVIDE_BY_ZERO ||
        c == EXCEPTION_STACK_OVERFLOW) {
        char path[MAX_PATH];
        FILE *f;
        CONTEXT *x = e->ContextRecord;
        sprintf(path, "%s\\crash.txt", g_dir);
        f = fopen(path, "a");
        if (f) {
            DWORD *sp = (DWORD *)x->Esp;
            int i;
            fprintf(f, "code=%08lx eip=%08lx addr=%08lx eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx ebp=%08lx esp=%08lx\n",
                    c, x->Eip, (DWORD)e->ExceptionRecord->ExceptionInformation[1], x->Eax, x->Ebx, x->Ecx, x->Edx,
                    x->Esi, x->Edi, x->Ebp, x->Esp);
            for (i = 0; i < 24 && !IsBadReadPtr(sp + i, 4); i++) fprintf(f, "%08lx ", sp[i]);
            fprintf(f, "\n");
            fclose(f);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void test_init(void)
{
    AddVectoredExceptionHandler(1, on_exc);
    if (!GetEnvironmentVariableA("HXJP_DIR", g_dir, MAX_PATH)) lstrcpyA(g_dir, ".");
    set_iat(0x595384, my_GetCursorPos, (void **)&o_GetCursorPos);
    if (GetEnvironmentVariableA("HXJP_FASTMOVIE", NULL, 0))
        set_iat(0x5953e8, my_SmackWait, (void **)&o_SmackWait);
}

static void push(int delay, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_nq < 64) { g_q[g_nq].delay = delay; g_q[g_nq].msg = msg; g_q[g_nq].wp = wp; g_q[g_nq].lp = lp; g_nq++; }
}

static void shot(BYTE *buf, const char *name)
{
    char path[MAX_PATH];
    FILE *f;
    BITMAPFILEHEADER fh = {0};
    BITMAPINFOHEADER ih = {0};
    RGBQUAD pal[256];
    int i, y;
    sprintf(path, "%s\\%s.bmp", g_dir, name);
    f = fopen(path, "wb");
    if (!f) return;
    for (i = 0; i < 256; i++) {
        pal[i].rgbRed = PALETTE[i].peRed; pal[i].rgbGreen = PALETTE[i].peGreen;
        pal[i].rgbBlue = PALETTE[i].peBlue; pal[i].rgbReserved = 0;
    }
    ih.biSize = sizeof(ih); ih.biWidth = 640; ih.biHeight = 480; ih.biPlanes = 1; ih.biBitCount = 8;
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(fh) + sizeof(ih) + sizeof(pal);
    fh.bfSize = fh.bfOffBits + 640 * 480;
    fwrite(&fh, sizeof(fh), 1, f); fwrite(&ih, sizeof(ih), 1, f); fwrite(pal, sizeof(pal), 1, f);
    for (y = 479; y >= 0; y--) fwrite(buf + y * 640, 640, 1, f);
    fclose(f);
}

static void dump_ids(void)
{
    char path[MAX_PATH];
    FILE *f;
    int i;
    sprintf(path, "%s\\ids.txt", g_dir);
    f = fopen(path, "w");
    if (!f) return;
    for (i = 0; i < 65536; i++) if (g_seen[i >> 3] & (1 << (i & 7))) fprintf(f, "%d\n", i);
    fclose(f);
}

static void run_cmds(BYTE *buf)
{
    char path[MAX_PATH], line[256], done[MAX_PATH];
    FILE *f;
    sprintf(path, "%s\\cmd.txt", g_dir);
    f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        int a = 0, b = 0;
        char s[200] = "", t[16] = "";
        if (sscanf(line, "key %d", &a) == 1) {
            push(0, WM_KEYDOWN, a, 1);
            push(3, WM_KEYUP, a, 0xC0000001);
        } else if (sscanf(line, "click %d %d %15s", &a, &b, t) >= 2) {
            int r = t[0] == 'r';
            g_mouse.x = a; g_mouse.y = b; g_have_mouse = 1;
            push(0, WM_MOUSEMOVE, 0, MAKELPARAM(a, b));
            push(2, r ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, r ? MK_RBUTTON : MK_LBUTTON, MAKELPARAM(a, b));
            push(4, r ? WM_RBUTTONUP : WM_LBUTTONUP, 0, MAKELPARAM(a, b));
        } else if (sscanf(line, "move %d %d", &a, &b) == 2) {
            g_mouse.x = a; g_mouse.y = b; g_have_mouse = 1;
            push(0, WM_MOUSEMOVE, g_btn, MAKELPARAM(a, b));
        } else if (sscanf(line, "shot %199s", s) == 1) {
            if (buf) shot(buf, s);
        } else if (sscanf(line, "say %d", &a) == 1) {
            ((void (__cdecl *)(int))0x412940)(a);   /* 上の枠に文字列表の ID の文を出す */
        } else if (sscanf(line, "down %d %d %15s", &a, &b, t) >= 2) {
            int r = t[0] == 'r';
            g_mouse.x = a; g_mouse.y = b; g_have_mouse = 1;
            push(0, WM_MOUSEMOVE, 0, MAKELPARAM(a, b));
            push(1, r ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, r ? MK_RBUTTON : MK_LBUTTON, MAKELPARAM(a, b));
            g_btn = r ? MK_RBUTTON : MK_LBUTTON;
        } else if (sscanf(line, "up %d %d %15s", &a, &b, t) >= 2) {
            int r = t[0] == 'r';
            g_mouse.x = a; g_mouse.y = b; g_have_mouse = 1;
            push(0, WM_MOUSEMOVE, 0, MAKELPARAM(a, b));
            push(1, r ? WM_RBUTTONUP : WM_LBUTTONUP, 0, MAKELPARAM(a, b));
            g_btn = 0;
        } else if (strncmp(line, "ids", 3) == 0) {
            dump_ids();
        }
    }
    fclose(f);
    sprintf(done, "%s\\cmd.done", g_dir);
    DeleteFileA(done);
    MoveFileA(path, done);
}

void test_frame(BYTE *buf)
{
    int i, j;
    if (!g_titled && HWND_GAME) {
        SetWindowTextA(HWND_GAME, "HXJP_TEST");
        g_titled = 1;
    }
    ACTIVE = 1;   /* 裏にあっても止めない */
    if (buf) Sleep(12);  /* 裏だと転送が待たないので速すぎて、原作の FPS の計算が 0 で割る */
    run_cmds(buf);
    if (g_btn && g_nq == 0) push(0, WM_MOUSEMOVE, g_btn, MAKELPARAM(g_mouse.x, g_mouse.y));
    for (i = 0; i < g_nq; ) {
        if (g_q[i].delay-- <= 0) {
            WNDPROC_GAME(HWND_GAME, g_q[i].msg, g_q[i].wp, g_q[i].lp);
            for (j = i; j < g_nq - 1; j++) g_q[j] = g_q[j + 1];
            g_nq--;
        } else i++;
    }
}
