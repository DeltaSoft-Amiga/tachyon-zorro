/* ==== lib/letras.dash: any alphabet (DeltaSoft-Amiga, Zorro's fork) ====
   The system's fonts and a TextFont have 224 letters. Here the letters that a page really has are given places in
   "sheets" of 128, each of one TrueType font: a sheet at a size is one more TextFont. No table of languages: the
   fonts are PROGDIR:fuentes/LiberationSans-Regular.ttf and every .ttf of FONTS:Unicode, by name; a letter goes to the
   first that has it. The texts are looked at when the page is read (_letras_ver), so that the sheets are full before
   the first of them becomes a font (then it is closed).
   Arabic letters are joined and right-to-left words turned round here; the joined letters of India are not made. */
#ifdef __amigaos__
#include <dos/dosextens.h>
#include <devices/keymap.h>
#include <proto/keymap.h>

long dash_fontweb_covers(const char *file, long code);
void *dash_fontweb_table(const char *file, long size, const unsigned long *table);

#define LT_FUENTES 48
#define LT_HOJAS 200
#define LT_PALABRA 256
static char lt_f[LT_FUENTES][108];
static int lt_nf = -1, lt_np;
static int lt_emoji;           /* a font of emoji is there: they keep their place in the text (_js_parecido, lib/texto.dash) */
typedef struct { ULONG t[224]; UBYTE f, n, cerrada, rtl; } LtHoja;     /* t: the code of each byte from 32 */
static LtHoja *lt_p[LT_HOJAS];
static ULONG *lt_k;             /* code -> sheet * 128 + place: open addressing, lt_n of lt_max taken */
static UWORD *lt_v;
static ULONG lt_n, lt_max;
typedef struct LtHecha { struct LtHecha *sig; LONG hoja, tam, fuente; } LtHecha;
static LtHecha *lt_hechas;

static void lt_cajon(const char *cajon, int solo)
{
    struct FileInfoBlock *fib;
    int desde = lt_nf, i, j;
    BPTR l = Lock((STRPTR)cajon, ACCESS_READ);
    if (!l) return;
    if ((fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL))) {
        if (Examine(l, fib))
            while (lt_nf < LT_FUENTES && ExNext(l, fib)) {
                char *n = (char *)fib->fib_FileName;
                int k = strlen(n);
                if (fib->fib_DirEntryType >= 0 || k < 5 || k > 80 || strcasecmp(n + k - 4, ".ttf")) continue;
                if (solo && strcasecmp(n, "LiberationSans-Regular.ttf")) continue;
                strcpy(lt_f[lt_nf], cajon);
                AddPart((STRPTR)lt_f[lt_nf], (STRPTR)n, 108);
                if (strstr(n, "Emoji")) lt_emoji = 1;
                lt_nf++;
            }
        FreeDosObject(DOS_FIB, fib);
    }
    UnLock(l);
    for (i = desde + 1; i < lt_nf; i++)
        for (j = i; j > desde && strcasecmp(lt_f[j - 1], lt_f[j]) > 0; j--) {
            char t[108];
            strcpy(t, lt_f[j]); strcpy(lt_f[j], lt_f[j - 1]); strcpy(lt_f[j - 1], t);
        }
}

LONG _letras_emoji(void) { return lt_emoji; }
/* How many fonts there are (0: everything as without this) */
LONG _letras_fuentes(void)
{
    if (lt_nf < 0) {
        struct Process *yo = (struct Process *)FindTask(NULL);
        APTR w = yo->pr_WindowPtr;
        lt_nf = 0;
        yo->pr_WindowPtr = (APTR)-1;
        lt_cajon("PROGDIR:fuentes", 1);
        lt_cajon("FONTS:Unicode", 0);
        yo->pr_WindowPtr = w;
    }
    return lt_nf;
}

static int lt_leer(const UBYTE **ps, ULONG *c)
{
    const UBYTE *s = *ps;
    ULONG v = *s++;
    int k = 0;
    if (v >= 0x80) {
        if ((v & 0xE0) == 0xC0) { v &= 0x1F; k = 1; }
        else if ((v & 0xF0) == 0xE0) { v &= 0x0F; k = 2; }
        else if ((v & 0xF8) == 0xF0) { v &= 0x07; k = 3; }
        else return 0;
        for (; k; k--) {
            if ((*s & 0xC0) != 0x80) return 0;
            v = (v << 6) | (*s++ & 0x3F);
        }
    }
    *ps = s; *c = v;
    return 1;
}

static int lt_invisible(ULONG c)
{
    return c < 32 || (c >= 0x7F && c < 0xA0) || c == 0xAD || (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) ||
           (c >= 0x2060 && c <= 0x2069) || (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF ||
           c == 0x20E3 || (c >= 0x1F3FB && c <= 0x1F3FF);     /* (the key around a digit; the colours of a skin) */
}
static int lt_marca(ULONG c)
{
    return (c >= 0x300 && c < 0x370) || (c >= 0x591 && c <= 0x5BD) || c == 0x5BF || c == 0x5C1 || c == 0x5C2 ||
           (c >= 0x64B && c <= 0x65F) || c == 0x670 || c == 0xE31 || (c >= 0xE34 && c <= 0xE3A) || (c >= 0xE47 && c <= 0xE4E);
}
static int lt_rtl(ULONG c)
{
    return (c >= 0x590 && c < 0x900) || (c >= 0xFB1D && c < 0xFE00) || (c >= 0xFE70 && c < 0xFEFF);
}
/* Chinese and Japanese: a line can end after any of them (but not before a closing sign) */
static int lt_suelta(ULONG c) { return (c >= 0x2E80 && c < 0xA000) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFFF0) || (c >= 0x20000 && c < 0x32000); }
static int lt_cierra(ULONG c)
{
    return c == 0x3001 || c == 0x3002 || (c >= 0x3009 && c <= 0x3011 && (c & 1)) || c == 0x30FC || c == 0xFF01 || c == 0xFF09 ||
           c == 0xFF0C || c == 0xFF0E || c == 0xFF1A || c == 0xFF1B || c == 0xFF1F || c == 0x3041 || c == 0x3083 || c == 0x3085 ||
           c == 0x3087 || c == 0x3063 || c == 0x30A3 || c == 0x30E3 || c == 0x30E5 || c == 0x30E7 || c == 0x30C3;
}
static int lt_abre(ULONG c) { return (c >= 0x3008 && c <= 0x3010 && !(c & 1)) || c == 0xFF08; }

static int lt_cual(ULONG c)            /* the font that has it, or -1 */
{
    int i;
    _letras_fuentes();
    for (i = 0; i < lt_nf; i++)
        if (dash_fontweb_covers(lt_f[i], c)) return i;
    return -1;
}

static ULONG lt_formas(ULONG c, int *n)
{
    static const UBYTE en[] = {
        0x80,0x81,0x83,0x85,0x87,0x89,0x8D,0x8F,0x93,0x95,0x99,0x9D,0xA1,0xA5,0xA9,0xAB,0xAD,0xAF,0xB1,0xB5,0xB9,0xBD,0xC1,0xC5,0xC9,0xCD,
        0,0,0,0,0,0, 0xD1,0xD5,0xD9,0xDD,0xE1,0xE5,0xE9,0xED,0xEF,0xF1,0xF5 };
    *n = 4;
    if (c >= 0x621 && c <= 0x64A && en[c - 0x621]) {
        *n = c == 0x64A ? 4 : en[c - 0x620] ? en[c - 0x620] - en[c - 0x621] : 4;
        return 0xFE00 + en[c - 0x621];
    }
    switch (c) {
    case 0x67E: return 0xFB56;
    case 0x686: return 0xFB7A;
    case 0x698: *n = 2; return 0xFB8A;
    case 0x6A9: return 0xFB8E;
    case 0x6AF: return 0xFB92;
    case 0x6CC: return 0xFBFC;
    }
    *n = 0;
    return 0;
}

/* The word's letters as they are drawn */
static int lt_formar(ULONG *v, int k)
{
    int i, j, sale = 0, n, sn, junta = 0, sigue;
    for (i = 0; i < k; i++) {
        ULONG f, c = v[i];
        if ((c == 0x93F || c == 0x9BF || c == 0x9C7 || c == 0x9C8) && sale > 0) {
            v[sale] = v[sale - 1]; v[sale - 1] = c; sale++;
            junta = 0;
            continue;
        }
        if (lt_marca(c)) { v[sale++] = c; continue; }
        if (!(f = lt_formas(c, &n))) { junta = c == 0x640; v[sale++] = c; continue; }
        for (j = i + 1; j < k && lt_marca(v[j]); j++) ;
        if (c == 0x644 && j == i + 1 && j < k && (v[j] == 0x622 || v[j] == 0x623 || v[j] == 0x625 || v[j] == 0x627)) {
            ULONG la = (v[j] == 0x622 ? 0xFEF5 : v[j] == 0x623 ? 0xFEF7 : v[j] == 0x625 ? 0xFEF9 : 0xFEFB) + junta;
            if (lt_cual(la) >= 0) { v[sale++] = la; junta = 0; i = j; continue; }
        }
        sigue = 0;
        if (n == 4 && j < k) { lt_formas(v[j], &sn); sigue = sn > 1 || v[j] == 0x640; }
        if (n > 1) {
            f += junta ? (sigue ? 3 : 1) : sigue ? 2 : 0;
            if (lt_cual(f) >= 0) c = f;
        }
        v[sale++] = c;
        junta = sigue;
    }
    return sale;
}

static int lt_buscar(ULONG c)          /* sheet * 128 + place, or -1 */
{
    ULONG i;
    if (!lt_max) return -1;
    for (i = (c * 40503UL) & (lt_max - 1); lt_k[i]; i = (i + 1) & (lt_max - 1))
        if (lt_k[i] == c) return lt_v[i];
    return -1;
}

static int lt_apuntar(ULONG c, UWORD v)
{
    ULONG i;
    if (lt_n * 2 >= lt_max) {
        ULONG m = lt_max ? lt_max * 2 : 512, *k = calloc(m, sizeof(ULONG)), *vk = lt_k, vm = lt_max;
        UWORD *w = malloc(m * sizeof(UWORD)), *vv = lt_v;
        if (!k || !w) { free(k); free(w); return 0; }
        lt_k = k; lt_v = w; lt_max = m; lt_n = 0;
        for (i = 0; i < vm; i++) if (vk[i]) lt_apuntar(vk[i], vv[i]);
        free(vk); free(vv);
    }
    for (i = (c * 40503UL) & (lt_max - 1); lt_k[i]; i = (i + 1) & (lt_max - 1)) ;
    lt_k[i] = c; lt_v[i] = v; lt_n++;
    return 1;
}

/* The letter's place, given now if it had none; -1: no font has it */
static int lt_sitio(ULONG c)
{
    int s = lt_buscar(c), f, i, r;
    LtHoja *h = NULL;
    if (s >= 0 || (f = lt_cual(c)) < 0) return s;
    r = lt_rtl(c);
    for (i = lt_np - 1; i >= 0; i--)
        if (lt_p[i]->f == f && lt_p[i]->rtl == r && !lt_p[i]->cerrada && lt_p[i]->n < 128) { h = lt_p[i]; break; }
    if (!h) {
        if (lt_np >= LT_HOJAS || !(h = calloc(1, sizeof(*h)))) return -1;
        i = lt_np;
        lt_p[lt_np++] = h;
        h->f = f; h->rtl = r;
        h->t[0] = 32;
    }
    if (!lt_apuntar(c, i * 128 + h->n)) return -1;
    h->t[96 + h->n] = c;
    return i * 128 + h->n++;
}

static int lt_letras(const char *u, LONG n, ULONG *v)
{
    const UBYTE *s = (const UBYTE *)u, *fin = s + n;
    ULONG c;
    int k = 0;
    while (s < fin && k < LT_PALABRA) {
        if (!lt_leer(&s, &c)) return -1;
        if (!lt_invisible(c)) v[k++] = c;
    }
    return s < fin ? -1 : lt_formar(v, k);
}

/* Has the sheet this letter of ASCII? Only the ones that its words have are in it: each one is drawn when it becomes a
   font, and a page of Wikipedia with 48 languages has as many sheets */
static int lt_ascii(int hoja, int c)
{
    LtHoja *h = lt_p[hoja];
    if (h->t[c - 32]) return 1;
    if (h->cerrada || !dash_fontweb_covers(lt_f[h->f], c)) return 0;
    h->t[c - 32] = c;
    return 1;
}
static ULONG lt_espejo(ULONG c);
static int lt_lado(ULONG c);

/* Quotes, dashes and dots: in a word with no other letters from here, the page's own font writes them as it can (' " -):
   as good to read, and an English page needs no font of ours */
static int lt_comun(ULONG c) { return (c >= 0x2010 && c <= 0x2015) || (c >= 0x2018 && c <= 0x201F) || c == 0x2026; }
/* 0: only those; 1: signs, and the letters beside them stay in the page's font; 2: letters of an alphabet */
static int lt_clase(const ULONG *v, int k)
{
    int i, r = 0;
    for (i = 0; i < k; i++)
        if (v[i] > 255 && !lt_comun(v[i])) {
            if (lt_lado(v[i]) || lt_marca(v[i])) return 2;
            r = 1;
        }
    return r;
}

/* A text of the page (UTF-8): places for its letters, word by word */
void _letras_ver(STRPTR u)
{
    static ULONG v[LT_PALABRA];
    const char *s = (const char *)u, *p;
    int i, k, alto, h, r;
    if (_letras_fuentes() == 0) return;
    while (*s) {
        while (*s && *(const UBYTE *)s <= 32) s++;
        for (p = s, alto = 0; *(const UBYTE *)s > 32 && s - p < 250; s++) if (*s & 0x80) alto = 1;
        while ((*s & 0xC0) == 0x80) s++;
        if (!alto || (k = lt_letras(p, s - p, v)) <= 0) continue;
        if ((alto = lt_clase(v, k)) == 0) continue;
        for (i = 0, h = -1; i < k; i++) if (v[i] > 255 && (r = lt_sitio(v[i])) >= 0 && h < 0) h = r >> 7;
        for (i = 0; alto == 2 && h >= 0 && i < k; i++) {
            if (v[i] > 255) { if ((r = lt_sitio(v[i])) >= 0) h = r >> 7; }
            else if (v[i] > 32 && v[i] < 127) { lt_ascii(h, v[i]); if (lt_p[h]->rtl) lt_ascii(h, lt_espejo(v[i])); }
        }
    }
}

/* ( for ) and so on, in a text that goes from right to left */
static ULONG lt_espejo(ULONG c)
{
    static const char a[] = "()[]{}<>";
    const char *p;
    if (c == 0xAB) return 0xBB;
    if (c == 0xBB) return 0xAB;
    return c < 128 && (p = strchr(a, (int)c)) ? (ULONG)a[(p - a) ^ 1] : c;
}

/* 2: right to left, 1: left to right, 0: a sign or a blank, that goes with its neighbours */
static int lt_lado(ULONG c)
{
    if (lt_rtl(c)) return 2;
    if (c < 128) return (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z');
    return !(c < 0xC0 || (c >= 0x2000 && c < 0x2C00) || (c >= 0x1F000 && c < 0x20000) || (c >= 0x3000 && c < 0x3020));
}

/* A text in pieces of one sheet and one direction each; how many. 0: it stays as it was (nothing in it needs this).
   base: 0 left to right, 1 right to left, -1 as its first letter. The pieces, in the order they are read (each one is
   already as it is drawn); with "vista", in the order they are drawn, from the left */
typedef struct { UBYTE t[LT_PALABRA + 1]; int hoja, corta, lado; } LtTrozo;
static LtTrozo *lt_z;           /* 64, made with the first text that needs them: 17 KB count on an Amiga of 10 MB */
LONG _letras_partir(STRPTR u, LONG base, LONG vista)
{
    static ULONG v[LT_PALABRA];
    static UBYTE d[LT_PALABRA];
    static int sitio[LT_PALABRA];
    int k, i, j, n = 0, b = 0, hoja = -1, alguna = 0, signos = 0, clase;
    if (_letras_fuentes() == 0 || (k = lt_letras((char *)u, strlen((char *)u), v)) <= 0) return 0;
    if ((clase = lt_clase(v, k)) == 0 && base != 1) return 0;
    if (!lt_z && !(lt_z = calloc(64, sizeof(*lt_z)))) return 0;
    for (i = 0; i < k; i++) {
        d[i] = lt_marca(v[i]) ? (i ? d[i - 1] : 1) : lt_lado(v[i]);
        if (d[i] == 0 && v[i] != ' ') signos = 1;
        if (base < 0 && d[i]) base = d[i] == 2;
        sitio[i] = v[i] > 255 ? lt_sitio(v[i]) : -1;
        if (sitio[i] >= 0) { alguna = 1; if (hoja < 0) hoja = sitio[i] >> 7; }
    }
    if (base < 0) base = 0;
    if (!alguna) {
        /* (in Hebrew, "1992." has its full stop on the left) */
        if (!base || !signos || (i = lt_sitio(0x2019)) < 0) return 0;
        hoja = i >> 7;
    }
    for (i = 0; i < k; i = j) {         /* the signs: as the letters on both sides, or as the paragraph */
        int a, c;
        for (j = i; j < k && d[j] == 0; j++) ;
        if (j == i) { j++; continue; }
        a = i ? d[i - 1] : base + 1;
        c = j < k ? d[j] : base + 1;
        while (i < j) d[i++] = a == c ? a : base + 1;
    }
    for (i = 0; i < k; i++) {
        ULONG c = d[i] == 2 ? lt_espejo(v[i]) : v[i];
        int s = sitio[i], h, byte, corta;
        int suya = clase == 1 && !base && c < 256;      /* (-1: the page's own font) */
        if (c >= 128 && s < 0 && !suya) s = lt_sitio(c);
        if (suya) { h = -1; byte = c; }
        else if (c < 128) { h = hoja; byte = c; }
        else if (s < 0) { h = hoja; byte = '?'; }
        else { h = s >> 7; byte = 128 + (s & 127); }
        /* (latin letters and signs that this font has not got: with the first that has them) */
        if (h >= 0 && byte < 128 && byte != ' ' && !lt_ascii(h, byte)) {
            int q = lt_sitio(byte);
            if (q >= 0) { h = q >> 7; byte = 128 + (q & 127); }
        }
        corta = i > 0 && !vista && ((lt_suelta(c) && !lt_cierra(c) && !lt_abre(v[i - 1])) ||
                (lt_suelta(v[i - 1]) && !lt_cierra(c) && c > 127 && !lt_abre(v[i - 1])) || (c >= 0xE40 && c <= 0xE44));
        if (n == 0 || h != lt_z[n - 1].hoja || d[i] != lt_z[n - 1].lado || corta) {
            if (n >= 64) break;
            if (n > 0) lt_z[n - 1].t[b] = 0;
            lt_z[n].hoja = h; lt_z[n].corta = corta; lt_z[n].lado = d[i];
            n++; b = 0;
        }
        lt_z[n - 1].t[b++] = byte;
        lt_z[n - 1].t[b] = 0;
        if (v[i] > 255) hoja = h;
    }
    for (i = 0; i < n; i++)
        if (lt_z[i].lado == 2 && lt_z[i].hoja >= 0) {        /* turned round, each mark behind its letter */
            UBYTE *t = lt_z[i].t;
            ULONG *q = lt_p[lt_z[i].hoja]->t;
            int l = strlen((char *)t), a, z;
            for (a = 0, z = l - 1; a < z; a++, z--) { UBYTE c = t[a]; t[a] = t[z]; t[z] = c; }
            for (a = 0; a < l; a++)
                if (lt_marca(q[t[a] - 32])) {
                    UBYTE c;
                    for (z = a; z < l - 1 && lt_marca(q[t[z] - 32]); z++) ;
                    c = t[z];
                    memmove(t + a + 1, t + a, z - a);
                    t[a] = c;
                    a = z;
                }
        }
    if (vista) {
        #define LT_VUELTA(a, z) { int x = (a), y = (z); for (; x < y; x++, y--) { \
            static UBYTE w[sizeof(LtTrozo)]; memcpy(w, &lt_z[x], sizeof(w)); lt_z[x] = lt_z[y]; memcpy(&lt_z[y], w, sizeof(w)); } }
        for (i = 0; i < n; i = j) {
            for (j = i; j < n && (lt_z[j].lado == 2) != base; j++) ;
            if (j > i) LT_VUELTA(i, j - 1) else j++;
        }
        if (base) LT_VUELTA(0, n - 1)
    }
    return n;
}

/* The character set of the letters that the keyboard gives, from the name of its keymap (AmigaOS 3 does not say it):
   7 Greek, 2 central European, 5 Cyrillic, 9 Turkish, 0 western */
LONG _letras_teclado(void)
{
    static const struct { const char *n; UBYTE j; } m[] = {
        { "greek", 7 }, { "gr", 7 }, { "ellin", 7 }, { "rus", 5 }, { "ukr", 5 }, { "bulg", 5 }, { "cyr", 5 }, { "pol", 2 }, { "pl", 2 },
        { "cz", 2 }, { "cs", 2 }, { "slo", 2 }, { "sk", 2 }, { "hun", 2 }, { "hu", 2 }, { "mag", 2 }, { "hr", 2 }, { "cro", 2 }, { "yu", 2 },
        { "rom", 2 }, { "ro", 2 }, { "tur", 9 }, { "tr", 9 } };
    static LONG es = -1;
    struct Library *KeymapBase;
    if (es >= 0) return es;
    es = 0;
    if ((KeymapBase = OpenLibrary((STRPTR)"keymap.library", 37))) {
        /* (the KeyMap of a keymap from DEVS:Keymaps is behind its Node, with the name) */
        struct KeyMap *k = AskKeyMapDefault();
        const char *n = k ? (const char *)((struct Node *)((UBYTE *)k - sizeof(struct Node)))->ln_Name : NULL;
        unsigned i;
        if (n && TypeOfMem((APTR)n))
            for (i = 0; i < sizeof(m) / sizeof(m[0]); i++)
                if (strlen(m[i].n) > 2 ? !strncasecmp(n, m[i].n, strlen(m[i].n)) : (!strncasecmp(n, m[i].n, 2) && !(((UBYTE)n[2] | 32) >= 'a' && ((UBYTE)n[2] | 32) <= 'z'))) {
                    es = m[i].j;
                    break;
                }
        CloseLibrary(KeymapBase);
    }
    return es;
}
STRPTR _letras_pieza(LONG i) { return _dash_str_dup((STRPTR)lt_z[i].t, TRUE); }
LONG _letras_hoja(LONG i) { return lt_z[i].hoja; }
LONG _letras_corta(LONG i) { return lt_z[i].corta; }
LONG _letras_lado(LONG i) { return lt_z[i].lado; }

/* The sheet as a font at tam px; 0 if there is no memory */
LONG _letras_abrir_hoja(LONG hoja, LONG tam)
{
    LtHecha *h;
    if (hoja < 0 || hoja >= lt_np) return 0;
    for (h = lt_hechas; h; h = h->sig) if (h->hoja == hoja && h->tam == tam) return h->fuente;
    if (!(h = malloc(sizeof(*h)))) return 0;
    lt_p[hoja]->cerrada = 1;
    h->hoja = hoja; h->tam = tam;
    h->fuente = (LONG)dash_fontweb_table(lt_f[lt_p[hoja]->f], tam, (const unsigned long *)lt_p[hoja]->t);
    h->sig = lt_hechas;
    lt_hechas = h;
    return h->fuente;
}

/* The Windows code page whose upper half is codigos (4 hexadecimal digits each) as a font of the file, at tam px */
LONG _letras_abrir_pagina(STRPTR fichero, LONG tam, STRPTR codigos)
{
    static ULONG t[224];
    int i, j;
    if (strlen((char *)codigos) < 128 * 4) return 0;
    for (i = 0; i < 96; i++) t[i] = 32 + i;
    for (i = 0; i < 128; i++) {
        ULONG c = 0;
        for (j = 0; j < 4; j++) {
            int d = codigos[i * 4 + j];
            c = c * 16 + (d <= '9' ? d - '0' : (d | 32) - 'a' + 10);
        }
        t[96 + i] = c;
    }
    return (LONG)dash_fontweb_table((char *)fichero, tam, (const unsigned long *)t);
}

void _letras_fin(void)          /* (the fonts themselves, dash_fontweb_cleanup) */
{
    while (lt_hechas) { LtHecha *h = lt_hechas; lt_hechas = h->sig; free(h); }
    while (lt_np > 0) free(lt_p[--lt_np]);
    free(lt_z); lt_z = NULL;
    free(lt_k); free(lt_v);
    lt_k = NULL; lt_v = NULL; lt_n = lt_max = 0;
}
#else
static int lt_emoji;
LONG _letras_emoji(void) { return 0; }
LONG _letras_fuentes(void) { return 0; }
void _letras_ver(STRPTR u) { (void)u; }
LONG _letras_partir(STRPTR u, LONG base, LONG vista) { (void)u; (void)base; (void)vista; return 0; }
LONG _letras_teclado(void) { return 0; }
STRPTR _letras_pieza(LONG i) { (void)i; return _dash_str_dup((STRPTR)"", TRUE); }
LONG _letras_hoja(LONG i) { (void)i; return 0; }
LONG _letras_corta(LONG i) { (void)i; return 0; }
LONG _letras_lado(LONG i) { (void)i; return 0; }
LONG _letras_abrir_hoja(LONG hoja, LONG tam) { (void)hoja; (void)tam; return 0; }
LONG _letras_abrir_pagina(STRPTR f, LONG tam, STRPTR c) { (void)f; (void)tam; (void)c; return 0; }
void _letras_fin(void) { }
#endif
