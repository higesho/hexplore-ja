/* 文字の描画・幅・折り返し（原作の 0x4164c0・0x416670・0x416160 の代わり）
   文字列は Shift_JIS。0x7F の次の 1 バイトは原作のフォントの字（é など）。 */
#include "hxjp.h"

typedef void (__cdecl *blit_t)(Ctx *c, int entry_off, BYTE *buf, int x, int y);
#define BLIT ((blit_t)0x41e4d0)

/* 日本語の字の画像の組（data.bin の中） */
typedef struct { WORD code; BYTE adv, bw; DWORD off; } Glyph;
typedef struct { int h, n; const Glyph *g; const BYTE *base; } JFont;

enum { K_SMALL, K_MID, K_BIG, K_N };
static JFont g_font[K_N];

/* 見た目：字の色・右下の影・まわりの縁取り（0 = 描かない）、字の上端のずらし */
typedef struct { int fill, shadow, outline, yoff; } Style;
static Style g_style[K_N] = {
    { 255, 0, 0, 2 },        /* smfnt（高さ 12）：色は原作の字から取る */
    { 143, 103, 224, 2 },    /* fnt10（高さ 20）：黄色、茶色の影、黒い縁 */
    { 244, 101, 224, 12 },   /* fnt16（高さ 41）：明るい黄色、茶色の影、黒い縁 */
};

int font_init(const BYTE *d, DWORD size)
{
    DWORD nf = *(DWORD *)(d + 16), i;
    if (nf != K_N) return 0;
    for (i = 0; i < nf; i++) {
        const BYTE *f = d + *(DWORD *)(d + 20 + i * 4);
        g_font[i].h = *(WORD *)f;
        g_font[i].n = *(WORD *)(f + 2);
        g_font[i].g = (const Glyph *)(f + 4);
        g_font[i].base = d;
    }
    return 1;
}

static int kind_of(Ctx *c)
{
    int h = c->lineh;
    if (h <= 14) return K_SMALL;
    if (h <= 28) return K_MID;
    return K_BIG;
}

static const Glyph *jglyph(int k, unsigned code)
{
    const JFont *f = &g_font[k];
    int lo = 0, hi = f->n - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (f->g[m].code == code) return &f->g[m];
        if (f->g[m].code < code) lo = m + 1; else hi = m - 1;
    }
    return NULL;
}

/* 原作のフォントの字の表の項目（12 バイト）。+2 が幅 */
static BYTE *oentry(Ctx *c, BYTE ch)
{
    return c->spr + *(int *)(c->spr + 0x18) + (ch - 32) * 12;
}

/* 小さいフォントは色違い（青・赤・白）があるので、原作の字の色をそのまま使う */
static int small_fill(Ctx *c)
{
    static BYTE *last;
    static int col = 255;
    int cnt[256] = {0}, best = 255, ch;
    if (c->spr == last) return col;
    for (ch = 'A'; ch <= 'z'; ch++) {
        BYTE *e = oentry(c, (BYTE)ch);
        int w = *(WORD *)(e + 2), h = *(WORD *)(e + 4), pos = 0;
        BYTE *p = c->spr + *(DWORD *)(e + 8);
        if (ch > 'Z' && ch < 'a') continue;
        while (pos < w * h) {
            int skip = p[0], n = p[1], j;
            p += 2;
            if (!skip && !n) break;
            pos += skip;
            for (j = 0; j < n; j++) cnt[p[j]]++;
            p += n; pos += n;
        }
    }
    for (ch = 0; ch < 256; ch++) if (cnt[ch] > cnt[best]) best = ch;
    last = c->spr;
    col = best;
    return col;
}

static void put(Ctx *c, BYTE *buf, int x, int y, int col)
{
    if (y < c->top || y > c->bottom || x < c->left || x > c->right) return;
    buf[y * c->pitch + x] = (BYTE)col;
}

static int bit(const Glyph *g, const DWORD *rows, int h, int x, int y)
{
    if (x < 0 || y < 0 || x >= g->bw || y >= h) return 0;
    return (rows[y] >> (31 - x)) & 1;
}

static void draw_jp(Ctx *c, BYTE *buf, int k, const Glyph *g, int x, int y)
{
    const JFont *f = &g_font[k];
    const DWORD *rows = (const DWORD *)(f->base + g->off);
    Style st = g_style[k];
    int gx, gy;
    if (k == K_SMALL) st.fill = small_fill(c);
    y += st.yoff;
    if (st.shadow || st.outline) {
        for (gy = -1; gy <= f->h; gy++)
            for (gx = -1; gx <= g->bw + 1; gx++) {
                if (bit(g, rows, f->h, gx, gy)) continue;
                if (st.shadow && (bit(g, rows, f->h, gx - 1, gy) || bit(g, rows, f->h, gx - 1, gy - 1) ||
                                  bit(g, rows, f->h, gx, gy - 1)))
                    put(c, buf, x + gx, y + gy, st.shadow);
                else if (st.outline && (bit(g, rows, f->h, gx + 1, gy) || bit(g, rows, f->h, gx, gy + 1) ||
                                        bit(g, rows, f->h, gx + 1, gy + 1) || bit(g, rows, f->h, gx - 1, gy + 1) ||
                                        bit(g, rows, f->h, gx + 1, gy - 1)))
                    put(c, buf, x + gx, y + gy, st.outline);
            }
    }
    for (gy = 0; gy < f->h; gy++)
        for (gx = 0; gx < g->bw; gx++)
            if (bit(g, rows, f->h, gx, gy)) put(c, buf, x + gx, y + gy, st.fill);
}

static int is_lead(BYTE b) { return (b >= 0x81 && b <= 0x9F) || (b >= 0xE0 && b <= 0xFC); }
static int is_trail(BYTE b) { return b >= 0x40 && b <= 0xFC && b != 0x7F; }

/* 1 字を読む。*len にバイト数、戻り値は 0=制御文字 1=原作の字 2=日本語の字。*o に原作の字、*g に日本語の字 */
static int next(Ctx *c, const BYTE *p, int *len, BYTE *o, const Glyph **g)
{
    if (p[0] < 0x20) { *len = 1; return 0; }
    if (p[0] == 0x7F && p[1] >= 0x20) { *len = 2; *o = p[1]; return 1; }
    if (is_lead(p[0]) && is_trail(p[1])) {
        const Glyph *j = jglyph(kind_of(c), (p[0] << 8) | p[1]);
        *len = 2;
        if (j) { *g = j; return 2; }
        *o = '?';
        return 1;
    }
    *len = 1;
    *o = p[0];
    return 1;
}

static int char_w(Ctx *c, const BYTE *p, int *len)
{
    BYTE o;
    const Glyph *g;
    int t = next(c, p, len, &o, &g);
    if (t == 2) return g->adv;
    if (t == 1) return *(WORD *)(oentry(c, o) + 2);
    return 0;
}

void __cdecl my_measure(Ctx *c, const char *s, int *w, int *h)
{
    const BYTE *p = (const BYTE *)s;
    int cur = 0, len;
    if (!w || !h) return;
    *w = 0; *h = 0;
    if (!c || !s) return;
    while (*p) {
        if (*p == '\n') {
            if (*w < cur) *w = cur;
            cur = 0;
            *h += c->lineh;
            p++;
            continue;
        }
        cur += char_w(c, p, &len);
        p += len;
    }
    if (cur || *w) {
        *h += c->lineh;
        if (*w < cur) *w = cur;
    }
}

void __cdecl my_draw(Ctx *c, const char *s, int align, BYTE *buf, int x, int y)
{
    const BYTE *p = (const BYTE *)s;
    int off = 0, x0 = x, len;
    if (!c || !s || !buf) return;
    if (align == 1 || align == 2) {
        int w, h;
        my_measure(c, s, &w, &h);
        off = c->right - c->left - w;
        if (align == 1) off /= 2;
    }
    while (*p) {
        BYTE o;
        const Glyph *g;
        int t = next(c, p, &len, &o, &g);
        if (t == 1) {
            BYTE *e = oentry(c, o);
            BLIT(c, (int)(e - c->spr), buf, x + off, y);
            x += *(WORD *)(e + 2);
        } else if (t == 2) {
            draw_jp(c, buf, kind_of(c), g, x + off, y);
            x += g->adv;
        } else if (*p == '\n') {
            y += c->lineh;
            x = x0;
        }
        p += len;
    }
}

/* 行頭に来てはいけない字・行末に来てはいけない字（Shift_JIS） */
static const char NO_START[] = "、。，．・：；？！゛゜ヽヾゝゞ々ー）］｝」』〕〉》】ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ…‥～";
static const char NO_END[] = "（［｛「『〔〈《【";

static int in_set(const char *set, const BYTE *p, int len)
{
    const BYTE *q = (const BYTE *)set;
    if (len == 1) return p[0] && strchr(")]}.,!?:;'\"%", p[0]) != NULL;
    while (*q) {
        if (q[0] == p[0] && q[1] == p[1]) return 1;
        q += 2;
    }
    return 0;
}

static int is_wide(const BYTE *p) { return is_lead(p[0]) && is_trail(p[1]); }

/* prev（長さ plen）と cur の間で折り返してよいか */
static int can_break(const BYTE *prev, int plen, const BYTE *cur, int clen)
{
    if (!is_wide(prev) && !is_wide(cur)) return 0;   /* 英字どうしは空白でだけ折り返す */
    if (in_set(NO_START, cur, clen)) return 0;
    if (in_set(NO_END, prev, plen)) return 0;
    return 1;
}

static void emit(Lines *o, const BYTE *a, const BYTE *b)
{
    int n = (int)(b - a);
    if (n > 79) n = 79;
    memcpy(o->line[o->count], a, n);
    o->line[o->count][n] = 0;
    o->count++;
}

static int width_of(Ctx *c, const BYTE *a, const BYTE *b)
{
    int w = 0, len;
    while (a < b) { w += char_w(c, a, &len); a += len; }
    return w;
}

int __cdecl my_wrap(Ctx *c, const char *s, Lines *o)
{
    const BYTE *p = (const BYTE *)s, *ls, *brk = NULL, *prev = NULL;
    int x, brkx = 0, skip = 0, plen = 0;
    if (!c || !s || !o) return 0;
    o->count = 0;
    o->maxx = c->left;
    x = c->left;
    ls = p;
    while (*p) {
        int len, w;
        if (o->count >= 25) { o->count = 25; return -1; }
        if (*p == '\n') {
            emit(o, ls, p);
            if (o->maxx < x - 1) o->maxx = x - 1;
            ls = p + 1; x = c->left; brk = NULL; prev = NULL;
            p++;
            continue;
        }
        w = char_w(c, p, &len);
        if (*p == ' ') { brk = p; brkx = x; skip = 1; }
        else if (prev && p > ls && can_break(prev, plen, p, len)) { brk = p; brkx = x; skip = 0; }
        if (x + w > c->right || (p + len) - ls > 79) {
            if (brk && brk > ls) {
                emit(o, ls, brk);
                if (o->maxx < brkx - 1) o->maxx = brkx - 1;
                ls = brk + skip;
                brk = NULL;
                if (ls > p) { x = c->left; p = ls; prev = NULL; continue; }
                x = c->left + width_of(c, ls, p);
            } else if (p > ls) {
                emit(o, ls, p);
                if (o->maxx < x - 1) o->maxx = x - 1;
                ls = p; x = c->left; brk = NULL;
            }
            if (o->count >= 25) { o->count = 25; return -1; }
        }
        x += w;
        prev = p; plen = len;
        p += len;
    }
    if (p != ls) {
        if (o->count >= 25) { o->count = 25; return -1; }
        emit(o, ls, p);
        if (o->maxx < x - 1) o->maxx = x - 1;
    }
    return o->count;
}
