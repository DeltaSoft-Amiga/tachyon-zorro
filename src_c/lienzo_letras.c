/* lienzo_letras.c: fillText, strokeText y measureText de un <canvas>. Las letras, por su contorno (el TTF de la página o la
   Liberation del paquete, que lee lib/documento.dash), así valen girados, tamaños y trazos; sin TTF, como en el Amiga con sus
   fuentes, los puntos de la letra (capa_texto). Lo incluye src_c/tachyon.c detrás de lienzo.c */
/* (su propia copia, solo con lo que usa: la de libimg.a y la de Dash, enlazadas a la vez, chocan) */
#define STBTT_STATIC
/* (sin su #include <math.h>: el del Amiga, third_party/quickjs/amiga/math.h, no se puede incluir dos veces) */
#define STBTT_ifloor(x) ((int)floor(x))
#define STBTT_iceil(x) ((int)ceil(x))
#define STBTT_sqrt(x) sqrt(x)
#define STBTT_pow(x, y) pow(x, y)
#define STBTT_fmod(x, y) fmod(x, y)
#define STBTT_cos(x) cos(x)
#define STBTT_acos(x) acos(x)
#define STBTT_fabs(x) fabs(x)
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_assert(x)
#include "../third_party/stb/stb_truetype.h"

/* Lo que trae Dash: los enganches de lib/documento.dash (_documento_enganchar) y lo último que dio */
static LONG (*_lz_da_letra)(const char *familia, LONG peso, LONG cursiva, LONG tam);
static LONG (*_lz_da_imagen)(_Dash_Nodo *doc, _Dash_Nodo *n);
static LONG (*_lz_da_version)(void);
static LONG (*_lz_da_estado)(_Dash_Nodo *doc, const char *familia, LONG peso, LONG cursiva);
static LONG _lz_dado[4];
static _LzImagen *_lz_dada = NULL;
/* i: 0, el TTF en memoria (0: no hay); 1, si hay que inclinarlo; 2, sin TTF, la fuente abierta; 3, su estilo (font_style) */
LONG lienzo_dar(LONG i, LONG v) { if (i >= 0 && i < 4) _lz_dado[i] = v; return 0; }
/* Los puntos de una imagen (k: 3 o 4 bytes cada uno), copiados */
LONG lienzo_dar_imagen(LONG puntos, LONG w, LONG h, LONG k) {
    const UBYTE *s = (const UBYTE *)puntos;
    UBYTE *d;
    LONG n;
    _lzi_soltar(_lz_dada);
    _lz_dada = s ? _lzi_nueva(w, h) : NULL;
    if (!_lz_dada) return 0;
    for (d = _lz_dada->p, n = w * h; n > 0; n--, s += k, d += 4) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = k == 4 ? s[3] : 255; }
    return 1;
}

typedef struct {
    char clave[160];
    stbtt_fontinfo f;
    LONG hay, inclina, fuente, estilo;
    double hang, ideo;                        /* sus líneas base (tabla BASE) */
    double asc, desc, easc, edesc, em;        /* de hhea y del cuadro, en partes del tamaño */
} _LzTipo;
#define LZ_TIPOS 12
static _LzTipo _lz_tipos[LZ_TIPOS];
static LONG _lz_tipo_prox = 0, _lz_tipo_version = -1;

/* hang e ideo de la tabla BASE, en partes del tamaño; se quedan como estaban si no los trae */
static LONG _lz_16(const UBYTE *p) { LONG v = ((LONG)p[0] << 8) | p[1]; return v > 32767 ? v - 65536 : v; }
static void _lz_bases(_LzTipo *t, const UBYTE *b, int en) {
    LONG n = _lz_16(b + en + 4), i, k;
    for (i = 0; i < n; i++) {
        const UBYTE *r = b + en + 12 + 16 * i, *e, *l, *g, *s;
        if (memcmp(r, "BASE", 4)) continue;
        e = b + (((ULONG)r[8] << 24) | ((ULONG)r[9] << 16) | ((ULONG)r[10] << 8) | r[11]);
        if (!_lz_16(e + 4)) return;
        e += _lz_16(e + 4);                                  /* el eje horizontal */
        if (!_lz_16(e) || !_lz_16(e + 2)) return;
        l = e + _lz_16(e); g = e + _lz_16(e + 2);
        if (_lz_16(g) < 1) return;
        s = g + _lz_16(g + 6);                               /* la primera escritura (DFLT) y sus valores */
        if (!_lz_16(s)) return;
        s += _lz_16(s);
        for (k = 0; k < _lz_16(l) && k < _lz_16(s + 2); k++) {
            double v = _lz_16(s + _lz_16(s + 4 + 2 * k) + 2) / t->em;
            if (!memcmp(l + 2 + 4 * k, "hang", 4)) t->hang = v;
            if (!memcmp(l + 2 + 4 * k, "ideo", 4)) t->ideo = v;
        }
        return;
    }
}

static _LzTipo *_lz_tipo(const char *familia, LONG peso, LONG cursiva, LONG tam) {
    char k[160];
    LONG i, a, d, g, v = _lz_da_version ? _lz_da_version() : 0;
    _LzTipo *t;
    if (v != _lz_tipo_version) { memset(_lz_tipos, 0, sizeof(_lz_tipos)); _lz_tipo_version = v; }
    if (strlen(familia) > 100) familia += strlen(familia) - 100;
    sprintf(k, "%ld|%ld|%ld|%s", (long)peso, (long)cursiva, (long)tam, familia);
    for (i = 0; i < LZ_TIPOS; i++) if (_lz_tipos[i].clave[0] && !strcmp(_lz_tipos[i].clave, k)) return &_lz_tipos[i];
    t = &_lz_tipos[_lz_tipo_prox];
    _lz_tipo_prox = (_lz_tipo_prox + 1) % LZ_TIPOS;
    memset(t, 0, sizeof(*t));
    memset(_lz_dado, 0, sizeof(_lz_dado));
    if (_lz_da_letra) _lz_da_letra(familia, peso, cursiva, tam);
    strcpy(t->clave, k);
    t->inclina = _lz_dado[1]; t->fuente = _lz_dado[2]; t->estilo = _lz_dado[3];
    if (_lz_dado[0]) {
        const unsigned char *b = (const unsigned char *)_lz_dado[0];
        int en = stbtt_GetFontOffsetForIndex(b, 0), aa, dd, gg;
        if (en >= 0 && stbtt_InitFont(&t->f, b, en)) {
            t->hay = 1;
            t->em = floor(1 / (double)stbtt_ScaleForMappingEmToPixels(&t->f, 1) + 0.5);
            stbtt_GetFontVMetrics(&t->f, &aa, &dd, &gg);
            /* (USE_TYPO_METRICS: las de OS/2 mandan sobre las de hhea) */
            {
                LONG n = _lz_16(b + en + 4), i;
                for (i = 0; i < n; i++) {
                    const UBYTE *r = b + en + 12 + 16 * i;
                    ULONG o = ((ULONG)r[8] << 24) | ((ULONG)r[9] << 16) | ((ULONG)r[10] << 8) | r[11];
                    int a2, d2, g2;
                    if (memcmp(r, "OS/2", 4)) continue;
                    if ((b[o + 63] & 0x80) && stbtt_GetFontVMetricsOS2(&t->f, &a2, &d2, &g2)) { aa = a2; dd = d2; }
                    break;
                }
            }
            t->asc = aa / t->em; t->desc = -dd / t->em;
            t->hang = t->asc * 0.8; t->ideo = -t->desc;
            _lz_bases(t, b, en);
            if (!stbtt_GetFontVMetricsOS2(&t->f, &aa, &dd, &gg) || aa - dd <= 0) stbtt_GetFontVMetrics(&t->f, &aa, &dd, &gg);
            if (aa - dd > 0) { t->easc = aa / (double)(aa - dd); t->edesc = 1 - t->easc; }
        }
    }
    if (!t->hay && t->fuente) {
        const struct TextFont *f = (const struct TextFont *)t->fuente;
        a = f->tf_Baseline; d = f->tf_YSize - a; g = tam > 0 ? tam : 1;
        t->asc = a / (double)g; t->desc = d / (double)g;
        t->hang = t->asc * 0.8; t->ideo = -t->desc;
        t->easc = a / (double)f->tf_YSize; t->edesc = 1 - t->easc;
    }
    return t;
}

static int _lz_sin_kern = 0;      /* fontKerning: none */
static int _lz_versal = 0;        /* 1, small-caps; 2, all-small-caps */
/* La mayúscula de una minúscula de Latin-1, griego o cirílico; la misma si no lo es */
static ULONG _lz_alta(ULONG c) {
    if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) || (c >= 0x430 && c <= 0x44F)) return c - 32;
    if (c >= 0x450 && c <= 0x45F) return c - 80;
    return c;
}
static ULONG _lz_utf8(const UBYTE **p) {
    const UBYTE *s = *p;
    ULONG c = *s++;
    int n = c < 0xC0 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
    if (n) c &= 0x3F >> n;
    while (n-- > 0 && (*s & 0xC0) == 0x80) c = (c << 6) | (*s++ & 0x3F);
    *p = s;
    return c;
}

/* Lo que mide el texto; caja: lo que manchan sus letras (x0, y0, x1, y1, hacia arriba) */
typedef struct { double ancho, x0, y0, x1, y1; } _LzMedida;
/* Con poner, además, sus contornos en el camino del lienzo l, desde x, y y con la x por fx */
static void _lz_recorrer(_Lienzo *l, _LzTipo *t, const char *familia, LONG peso, LONG cursiva, double tam, const char *texto, double ls, double ws,
        int poner, double x, double y, double fx, _LzMedida *r) {
    const UBYTE *s = (const UBYTE *)texto;
    double en = 0;
    int antes = 0;
    _LzTipo *ultimo = NULL;
    r->ancho = 0; r->x0 = r->y0 = 1e30; r->x1 = r->y1 = -1e30;
    while (*s) {
        ULONG c = _lz_utf8(&s);
        _LzTipo *q = t;
        int g, av, lsb, x0, y0, x1, y1, n, i;
        double k, chico = 1;
        if (c < 32) c = 32;
        if (_lz_versal) { ULONG a = _lz_alta(c); if (a != c || (_lz_versal == 2 && c > 64)) { c = a; chico = 0.7; } }
        if ((c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || c == 0xFEFF || (c >= 0xFE00 && c <= 0xFE0F)) continue;
        g = stbtt_FindGlyphIndex(&q->f, (int)c);
        if (!g && c == 0xA0) g = stbtt_FindGlyphIndex(&q->f, 32);
        if (!g && c > 32) {
            _LzTipo *o = _lz_tipo("sans-serif", peso, cursiva, (LONG)(tam + 0.5));
            if (o->hay && o != t) { int h = stbtt_FindGlyphIndex(&o->f, (int)c); if (h) { g = h; q = o; } }
            if (!g && c >= 0x2100 && c < 0x3000) {
                /* (y los signos: third_party/signos) */
                int h;
                o = _lz_tipo("TachyonSignos.ttf", 400, 0, (LONG)(tam + 0.5));
                h = !o->hay ? 0 : stbtt_FindGlyphIndex(&o->f, c == 0x2705 ? 0x2714 : c == 0x274C ? 0x2716 : c == 0x2B50 ? 0x2605 : (int)c);
                if (h) { g = h; q = o; }
            }
        }
        k = tam * chico / q->em;
        if (ultimo == q && antes && !_lz_sin_kern) en += stbtt_GetGlyphKernAdvance(&q->f, antes, g) * k;
        if (stbtt_GetGlyphBox(&q->f, g, &x0, &y0, &x1, &y1)) {
            if (en + x0 * k < r->x0) r->x0 = en + x0 * k;
            if (en + x1 * k > r->x1) r->x1 = en + x1 * k;
            if (y0 * k < r->y0) r->y0 = y0 * k;
            if (y1 * k > r->y1) r->y1 = y1 * k;
            if (poner) {
                stbtt_vertex *v = NULL;
                double sk = q->inclina ? 0.2 : 0;
                n = stbtt_GetGlyphShape(&q->f, g, &v);
#define _LX(a, b) (x + (en + ((a) + (b) * sk) * k) * fx)
#define _LY(b) (y - (b) * k)
                for (i = 0; i < n; i++) {
                    stbtt_vertex *w = &v[i];
                    if (w->type == STBTT_vmove) { _lz_close(l); _lz_move(l, _LX(w->x, w->y), _LY(w->y)); }
                    else if (w->type == STBTT_vline) _lz_line(l, _LX(w->x, w->y), _LY(w->y));
                    else if (w->type == STBTT_vcurve) _lz_bezier(l, _LX(w->cx, w->cy), _LY(w->cy), _LX(w->cx, w->cy), _LY(w->cy), _LX(w->x, w->y), _LY(w->y), 1);
                    else _lz_bezier(l, _LX(w->cx, w->cy), _LY(w->cy), _LX(w->cx1, w->cy1), _LY(w->cy1), _LX(w->x, w->y), _LY(w->y), 0);
                }
                if (n) _lz_close(l);
                stbtt_FreeShape(&q->f, v);
            }
        }
        stbtt_GetGlyphHMetrics(&q->f, g, &av, &lsb);
        en += av * k + ls;
        if (c == 32 || c == 0xA0) en += ws;
        antes = g; ultimo = q;
    }
    r->ancho = en;
    if (r->x1 < r->x0) r->x0 = r->x1 = r->y0 = r->y1 = 0;
}

/* Las letras de puntos: su texto en Latin-1 y lo que mide */
static char *_lz_latin1(const char *t) {
    char *r = (char *)malloc(strlen(t) + 1), *p = r;
    const UBYTE *s = (const UBYTE *)t;
    if (!r) return NULL;
    while (*s) { ULONG c = _lz_utf8(&s); *p++ = (char)(c < 32 ? 32 : c > 255 ? '?' : c); }
    *p = 0;
    return r;
}
static LONG _lz_ancho_puntos(const struct TextFont *f, const char *t, LONG aparte) {
    const UBYTE *s = (const UBYTE *)t;
    LONG r = 0;
    for (; *s; s++) {
        LONG i = *s < f->tf_LoChar || *s > f->tf_HiChar ? f->tf_HiChar - f->tf_LoChar + 1 : *s - f->tf_LoChar;
        if (!f->tf_CharLoc) r += 8;
        else r += (f->tf_CharKern ? ((const WORD *)f->tf_CharKern)[i] : 0) + ((f->tf_Flags & 0x20) && f->tf_CharSpace ? ((const WORD *)f->tf_CharSpace)[i] : f->tf_XSize);
        r += aparte;
    }
    return r;
}

static void _lz_apartar(_Lienzo *l, int vuelve);

/* que: 0 fillText, 1 strokeText, 2 measureText. lado: 0 izquierda, 1 derecha, 2 centro. base: 0 alphabetic, 1 top, 2 hanging,
   3 middle, 4 ideographic, 5 bottom. m: los doce números de TextMetrics */
static void _lz_letras(_Lienzo *l, int que, const char *familia, LONG peso, LONG cursiva, double tam, const char *texto, double x, double y,
        int lado, int base, double maxw, double ls, double ws, double *m) {
    _LzTipo *t = _lz_tipo(familia, peso, cursiva, (LONG)(tam + 0.5));
    _LzMedida r;
    double dy, fx = 1, corre;
    char *lat = NULL;
    memset(&r, 0, sizeof(r));
    if (t->hay) _lz_recorrer(l, t, familia, peso, cursiva, tam, texto, ls, ws, 0, 0, 0, 1, &r);
    else if (t->fuente) {
        const struct TextFont *f = (const struct TextFont *)t->fuente;
        lat = _lz_latin1(texto);
        if (!lat) return;
        r.ancho = _lz_ancho_puntos(f, lat, (LONG)ls);
        r.x1 = r.ancho; r.y1 = f->tf_Baseline; r.y0 = (double)f->tf_Baseline - f->tf_YSize;
    } else { memset(m, 0, 12 * sizeof(double)); return; }
    switch (base) {
    case 1: dy = t->easc * tam; break;
    case 2: dy = t->hang * tam; break;
    case 3: dy = (t->easc - t->edesc) / 2 * tam; break;
    case 4: dy = t->ideo * tam; break;
    case 5: dy = -t->edesc * tam; break;
    default: dy = 0;
    }
    corre = lado == 1 ? -r.ancho : lado == 2 ? -r.ancho / 2 : 0;
    m[0] = r.ancho; m[1] = -(corre + r.x0); m[2] = corre + r.x1;
    m[3] = t->asc * tam - dy; m[4] = t->desc * tam + dy;
    m[5] = r.y1 - dy; m[6] = -r.y0 + dy;
    m[7] = t->easc * tam - dy; m[8] = t->edesc * tam + dy;
    m[9] = t->hang * tam - dy; m[10] = -dy; m[11] = t->ideo * tam - dy;
    if (que == 2 || !l->rgb) { free(lat); return; }
    if (maxw < r.ancho) { if (!(maxw > 0)) { free(lat); return; } fx = maxw / r.ancho; }
    x += corre * fx; y += dy;
    if (t->hay) {
        _LzFuente f;
        _lz_apartar(l, 0);
        _lz_recorrer(l, t, familia, peso, cursiva, tam, texto, ls, ws, 1, x, y, fx, &r);
        if (que == 1) _lz_trazar(l, l->px, l->py, l->nuevo, l->n);
        else if (_lz_fuente(l, 0, &f)) _lz_pintar(l, l->px, l->py, l->nuevo, l->n, 0, &f);
        _lz_apartar(l, 1);
    } else {
        const struct TextFont *f = (const struct TextFont *)t->fuente;
        LONG h = f->tf_YSize, w = (LONG)r.ancho + h, n;
        _LzPintura *p = que ? l->e.tp : l->e.rp;
        ULONG c = p && p->n ? p->col[0] : que ? l->e.trazo : l->e.relleno;
        _LzImagen *im = _lzi_nueva(w, h);
        if (im) {
            UBYTE *b = (UBYTE *)_BAJO_CALLOC(w * h * 4);    /* (capa_texto toma un LONG: por debajo de 2 GB) */
            if (b) {
                memset(b, 0, w * h * 4);
                capa_texto((LONG)b, w, h, t->fuente, t->estilo, lat, 0, 0, (LONG)(c & 0xFFFFFF), (LONG)ls);
                memcpy(im->p, b, w * h * 4);
                _BAJO_FREE(b);
            }
            if ((c >> 24) < 255) for (n = 0; n < w * h; n++) im->p[4 * n + 3] = (UBYTE)_lz_div(im->p[4 * n + 3] * (LONG)(c >> 24));
            _lz_dibujar(l, im, 0, 0, w, h, x, y - f->tf_Baseline, w * fx, h);
            _lzi_soltar(im);
        }
    }
    free(lat);
}
