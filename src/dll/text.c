/* 訳の表：ID から Shift_JIS の訳文を返す */
#include "hxjp.h"
#include <stdlib.h>

static BYTE *g_data;     /* data.bin の写し（書き換えられても困らないように確保した領域） */
static DWORD g_size;
static DWORD g_nstr;
static const DWORD *g_index;  /* id, 位置 の組 */

/* 訳のない文字列で 0x80 以上の字（é など）を含むもの：0x7F を前に付けた写しを ID ごとに持つ */
#define ESC_MAX 64
static struct { unsigned id; const char *src; char *esc; } g_esc[ESC_MAX];
static int g_nesc;

const BYTE *data_get(DWORD *size)
{
    HRSRC r;
    HGLOBAL g;
    if (g_data) { *size = g_size; return g_data; }
    r = FindResourceA(g_self, MAKEINTRESOURCEA(1), (LPCSTR)RT_RCDATA);
    if (!r) return NULL;
    g = LoadResource(g_self, r);
    if (!g) return NULL;
    g_size = SizeofResource(g_self, r);
    g_data = (BYTE *)malloc(g_size);
    memcpy(g_data, LockResource(g), g_size);
    *size = g_size;
    return g_data;
}

int text_init(void)
{
    DWORD size;
    const BYTE *d = data_get(&size);
    if (!d || size < 16 || memcmp(d, "HXJP", 4) != 0) return 0;
    g_nstr = *(DWORD *)(d + 8);
    g_index = (const DWORD *)(d + *(DWORD *)(d + 12));
    return 1;
}

static const char *escape(unsigned id, const char *s)
{
    const BYTE *p;
    char *e, *q;
    int i, n = 0;
    for (p = (const BYTE *)s; *p; p++) if (*p >= 0x80) n++;
    if (!n) return s;
    for (i = 0; i < g_nesc; i++)
        if (g_esc[i].id == id && g_esc[i].src == s) return g_esc[i].esc;
    e = q = (char *)malloc(lstrlenA(s) + n + 1);
    for (p = (const BYTE *)s; *p; p++) {
        if (*p >= 0x80) *q++ = 0x7F;
        *q++ = (char)*p;
    }
    *q = 0;
    if (g_nesc < ESC_MAX) {
        g_esc[g_nesc].id = id; g_esc[g_nesc].src = s; g_esc[g_nesc].esc = e; g_nesc++;
    }
    return e;
}

const char *text_get(unsigned id, const char *orig)
{
    int lo = 0, hi = (int)g_nstr - 1;
#ifdef HXJP_TEST
    if (GetEnvironmentVariableA("HXJP_EN", NULL, 0)) return escape(id, orig);
#endif
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        unsigned k = g_index[mid * 2];
        if (k == id) return (const char *)(g_data + g_index[mid * 2 + 1]);
        if (k < id) lo = mid + 1; else hi = mid - 1;
    }
    return escape(id, orig);
}
