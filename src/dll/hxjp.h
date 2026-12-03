/* Hexplore 日本語化 dsound.dll の共通の宣言 */
#pragma once
#include <windows.h>

/* ゲームの描画先の情報（文字の描画にも使う）。原作の 0x4164c0 などが受け取る構造 */
typedef struct {
    int top, bottom, left, right; /* 描いてよい範囲（両端を含む） */
    int pitch;                    /* 1 行のバイト数 */
    int unk14;
    BYTE *spr;                    /* フォントのスプライト（SPRB） */
    int spacing;                  /* 複数行のときの行の詰め */
    int lineh;                    /* 1 行の高さ（字の枠の高さ） */
} Ctx;

/* 折り返しの結果（原作 0x416160 の 3 番目の引数） */
typedef struct {
    int count;
    char line[25][80];
    int maxx;  /* +0x7d4 いちばん右の x */
} Lines;

/* 文字列表の取り出し結果（0x4160a0 の 3 番目の引数） */
typedef struct { const char *str; int a, b; } StrOut;

/* main.c */
void hook_jmp(DWORD addr, void *fn, int n, void **tramp);
extern HMODULE g_self;

/* text.c */
int text_init(void);
const char *text_get(unsigned id, const char *orig);

/* font.c */
int font_init(const BYTE *data, DWORD size);
void __cdecl my_draw(Ctx *c, const char *s, int align, BYTE *buf, int x, int y);
void __cdecl my_measure(Ctx *c, const char *s, int *w, int *h);
int  __cdecl my_wrap(Ctx *c, const char *s, Lines *o);

/* 埋め込んだデータ */
const BYTE *data_get(DWORD *size);

#ifdef HXJP_TEST
void test_init(void);
void test_frame(BYTE *buf);
void test_log_str(unsigned id);
#endif
