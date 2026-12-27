/* lienzo.c: lo que un <canvas> no sabía hacer deprisa y mal, hecho despacio y bien: bordes suavizados, recortes, degradados,
   patrones, imágenes, sombras, trazos con uniones y rayas, y todos los modos de mezcla. Lo incluye src_c/tachyon.c detrás de lo
   básico del lienzo, que sigue pintando lo sencillo cuando lienzo_fino es 0 (en el Amiga). */

LONG lienzo_fino(LONG si) { _lz_fino = si; return 0; }

/* === Imágenes, degradados y patrones, compartidos (refs) === */

static _LzImagen *_lzi_nueva(LONG w, LONG h) {
    _LzImagen *i;
    if (w < 1 || h < 1 || (double)w * h > 33554432.0) return NULL;
    i = (_LzImagen *)calloc(1, sizeof(_LzImagen));
    if (!i) return NULL;
    i->p = (UBYTE *)calloc((size_t)w * h, 4);
    if (!i->p) { free(i); return NULL; }
    i->refs = 1; i->w = w; i->h = h;
    return i;
}
static void _lzi_soltar(_LzImagen *i) { if (i && --i->refs <= 0) { free(i->p); free(i); } }
static void _lzp_soltar(_LzPintura *p) {
    if (!p || --p->refs > 0) return;
    _lzi_soltar(p->im);
    free(p->pos); free(p->col); free(p);
}
static void _lzr_soltar(_LzRecorte *r) { if (r && --r->refs <= 0) free(r); }
static void _lzf_soltar(_LzFiltro *f) { if (f && --f->refs <= 0) free(f); }
static void _lz_e_coger(_LzEstado *e) { if (e->rp) e->rp->refs++; if (e->tp) e->tp->refs++; if (e->rec) e->rec->refs++; if (e->filtro) e->filtro->refs++; }
static void _lz_e_soltar(_LzEstado *e) {
    _lzp_soltar(e->rp); _lzp_soltar(e->tp); _lzr_soltar(e->rec); _lzf_soltar(e->filtro);
    e->rp = e->tp = NULL; e->rec = NULL; e->filtro = NULL;
}

/* La matriz al revés; 0 si no la tiene */
static int _lz_inversa(const double *m, double *r) {
    double d = m[0] * m[3] - m[1] * m[2];
    if (d == 0 || d != d) return 0;
    r[0] = m[3] / d; r[1] = -m[1] / d; r[2] = -m[2] / d; r[3] = m[0] / d;
    r[4] = (m[2] * m[5] - m[3] * m[4]) / d; r[5] = (m[1] * m[4] - m[0] * m[5]) / d;
    return 1;
}
static void _lz_por(const double *a, const double *b, double *r) {
    double t[6];
    t[0] = a[0] * b[0] + a[2] * b[1]; t[1] = a[1] * b[0] + a[3] * b[1];
    t[2] = a[0] * b[2] + a[2] * b[3]; t[3] = a[1] * b[2] + a[3] * b[3];
    t[4] = a[0] * b[4] + a[2] * b[5] + a[4]; t[5] = a[1] * b[4] + a[3] * b[5] + a[5];
    memcpy(r, t, sizeof(t));
}

/* === De dónde sale el color de cada punto === */

typedef struct {
    LONG tipo;                  /* 0: un color; 1, 2 y 3: degradado lineal, radial y cónico; 4: patrón; 5: imagen (sx0..sy1) */
    ULONG c;
    _LzPintura *p;
    _LzImagen *im;
    double inv[6];              /* del punto del lienzo al del dibujo */
    double sx0, sy0, sx1, sy1;
    LONG suave;
} _LzFuente;

static ULONG _lz_parada_en(_LzPintura *p, double t) {
    LONG i, k;
    double f;
    ULONG a, b, r = 0;
    if (p->n < 1) return 0;
    if (t <= p->pos[0]) return p->col[0];
    if (t >= p->pos[p->n - 1]) return p->col[p->n - 1];
    for (i = 1; i < p->n && p->pos[i] <= t; i++) ;
    f = p->pos[i] > p->pos[i - 1] ? (t - p->pos[i - 1]) / (p->pos[i] - p->pos[i - 1]) : 1;
    a = p->col[i - 1]; b = p->col[i];
    for (k = 0; k < 32; k += 8) {
        double x = (double)((a >> k) & 255), y = (double)((b >> k) & 255);
        r |= (ULONG)(x + (y - x) * f + 0.5) << k;
    }
    return r;
}

/* Un punto de la imagen (0 fuera, si no se repite) */
static void _lz_uno(_LzImagen *im, LONG x, LONG y, float k, float *s) {
    UBYTE *q = im->p + ((size_t)y * im->w + x) * 4;
    float a = q[3] * k;
    s[0] += q[0] * a; s[1] += q[1] * a; s[2] += q[2] * a; s[3] += a;
}
static LONG _lz_vuelta_a(LONG x, LONG n) { x %= n; return x < 0 ? x + n : x; }
static ULONG _lz_de_imagen(_LzFuente *f, double u, double v) {
    _LzImagen *im = f->im;
    LONG x, y, i, j, xx, yy;
    if (f->tipo == 5) {
        if (u < f->sx0) u = f->sx0;
        if (v < f->sy0) v = f->sy0;
        if (u > f->sx1) u = f->sx1;
        if (v > f->sy1) v = f->sy1;
    } else {
        if (!(f->p->rx) && (u < 0 || u >= im->w)) return 0;
        if (!(f->p->ry) && (v < 0 || v >= im->h)) return 0;
        if (u < -1e8 || u > 1e8 || v < -1e8 || v > 1e8) return 0;
    }
    if (!f->suave) {
        x = (LONG)floor(u); y = (LONG)floor(v);
        if (f->tipo == 5) {
            LONG lx = (LONG)ceil(f->sx1) - 1, ly = (LONG)ceil(f->sy1) - 1;
            if (x > lx) x = lx;
            if (y > ly) y = ly;
            if (x < 0 || y < 0 || x >= im->w || y >= im->h) return 0;
        } else { x = _lz_vuelta_a(x, im->w); y = _lz_vuelta_a(y, im->h); }
        { UBYTE *q = im->p + ((size_t)y * im->w + x) * 4;
          return ((ULONG)q[3] << 24) | ((ULONG)q[0] << 16) | ((ULONG)q[1] << 8) | q[2]; }
    }
    {
        double a = u - 0.5, b = v - 0.5;
        float fx, fy, s[4] = {0, 0, 0, 0};
        x = (LONG)floor(a); y = (LONG)floor(b); fx = (float)(a - x); fy = (float)(b - y);
        if (fx < 0.002f) fx = 0; else if (fx > 0.998f) { fx = 0; x++; }
        if (fy < 0.002f) fy = 0; else if (fy > 0.998f) { fy = 0; y++; }
        for (j = 0; j < 2; j++) for (i = 0; i < 2; i++) {
            float k = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            if (k == 0) continue;
            xx = x + i; yy = y + j;
            if (f->tipo == 5) {
                LONG x0 = (LONG)floor(f->sx0), y0 = (LONG)floor(f->sy0), x1 = (LONG)ceil(f->sx1) - 1, y1 = (LONG)ceil(f->sy1) - 1;
                if (xx < x0) xx = x0;
                if (yy < y0) yy = y0;
                if (xx > x1) xx = x1;
                if (yy > y1) yy = y1;
                if (xx < 0 || yy < 0 || xx >= im->w || yy >= im->h) continue;
            } else {
                if (f->p->rx) xx = _lz_vuelta_a(xx, im->w); else if (xx < 0) xx = 0; else if (xx >= im->w) xx = im->w - 1;
                if (f->p->ry) yy = _lz_vuelta_a(yy, im->h); else if (yy < 0) yy = 0; else if (yy >= im->h) yy = im->h - 1;
            }
            _lz_uno(im, xx, yy, k, s);
        }
        if (s[3] <= 0.25f) return 0;
        return ((ULONG)(s[3] + 0.5f) << 24) | ((ULONG)(s[0] / s[3] + 0.5f) << 16) | ((ULONG)(s[1] / s[3] + 0.5f) << 8) | (ULONG)(s[2] / s[3] + 0.5f);
    }
}

static ULONG _lz_color_en(_LzFuente *f, double dx, double dy) {
    double x, y, t;
    const double *c;
    if (f->tipo == 0) return f->c;
    x = f->inv[0] * dx + f->inv[2] * dy + f->inv[4];
    y = f->inv[1] * dx + f->inv[3] * dy + f->inv[5];
    if (f->tipo >= 4) return _lz_de_imagen(f, x, y);
    c = f->p->c;
    if (f->tipo == 1) {
        double vx = c[2] - c[0], vy = c[3] - c[1], l2 = vx * vx + vy * vy;
        if (l2 == 0) return 0;
        t = ((x - c[0]) * vx + (y - c[1]) * vy) / l2;
    } else if (f->tipo == 3) {
        if (f->p->n < 1) return 0;
        t = (atan2(y - c[1], x - c[0]) - c[2]) / (2 * M_PI);
        t -= floor(t);
    } else {
        /* c: x0, y0, r0, x1, y1, r1. El mayor w con r(w) >= 0 cuyo círculo pasa por el punto */
        double cdx = c[3] - c[0], cdy = c[4] - c[1], dr = c[5] - c[2], px = x - c[0], py = y - c[1];
        double A = cdx * cdx + cdy * cdy - dr * dr, B = px * cdx + py * cdy + c[2] * dr, C = px * px + py * py - c[2] * c[2], D;
        if (cdx == 0 && cdy == 0 && dr == 0) return 0;
        if (fabs(A) < 1e-9) {
            if (B == 0) return 0;
            t = C / (2 * B);
            if (c[2] + t * dr < 0) return 0;
        } else {
            D = B * B - A * C;
            if (D < 0) return 0;
            D = sqrt(D);
            { double t1 = (B + D) / A, t2 = (B - D) / A;
              if (t1 < t2) { double q = t1; t1 = t2; t2 = q; }
              if (c[2] + t1 * dr >= 0) t = t1;
              else if (c[2] + t2 * dr >= 0) t = t2;
              else return 0; }
        }
    }
    return _lz_parada_en(f->p, t);
}

/* La de fillStyle (0) o strokeStyle (1); 0 si no pinta nada */
static int _lz_fuente(_Lienzo *l, int trazo, _LzFuente *f) {
    _LzPintura *p = trazo ? l->e.tp : l->e.rp;
    memset(f, 0, sizeof(*f));
    f->c = trazo ? l->e.trazo : l->e.relleno;
    if (!p) return 1;
    f->tipo = p->tipo; f->p = p; f->im = p->im; f->suave = l->e.suave;
    if (p->tipo == 4) {
        double m[6];
        if (!p->im) return 0;
        _lz_por(l->m, p->m, m);
        return _lz_inversa(m, f->inv);
    }
    return p->n > 0 && _lz_inversa(l->m, f->inv);
}

/* === De un camino a lo que tapa de cada punto === */

typedef struct { LONG x0, y0, w, h; UBYTE *c; } _LzManto;
typedef struct { double x0, y0, x1, y1; int dir; } _LzLado;
typedef struct { double x; int dir; } _LzCruce;
#define LZ_SUB 16

static int _lz_por_y(const void *a, const void *b) {
    double d = ((const _LzLado *)a)->y0 - ((const _LzLado *)b)->y0;
    return d < 0 ? -1 : d > 0;
}
static void _lz_trozo(LONG *a, LONG w, double xa, double xb, LONG peso) {
    LONG i, j, k;
    if (xa < 0) xa = 0;
    if (xb > w) xb = w;
    if (!(xb > xa)) return;
    i = (LONG)xa; j = (LONG)xb;
    if (i == j) { a[i] += (LONG)((xb - xa) * peso + 0.5); return; }
    a[i] += (LONG)((i + 1 - xa) * peso + 0.5);
    for (k = i + 1; k < j; k++) a[k] += peso;
    if (j < w) a[j] += (LONG)((xb - j) * peso + 0.5);
}

/* Lo que tapa el camino en la zona zx, zy, zw, zh (y nada más que donde está). 0: nada */
static int _lz_mancha(double *px, double *py, UBYTE *nuevo, LONG n, int parimpar, LONG zx, LONG zy, LONG zw, LONG zh, _LzManto *r) {
    double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30, sy;
    LONG i, j, k, nl = 0, na = 0, sig = 0, fila, s, ini;
    _LzLado *la; LONG *act; _LzCruce *cr; LONG *acc;
    r->c = NULL;
    if (n < 3 || zw < 1 || zh < 1) return 0;
    for (i = 0; i < n; i++) {
        if (!(px[i] > -1e7 && px[i] < 1e7 && py[i] > -1e7 && py[i] < 1e7)) { if (px[i] != px[i] || py[i] != py[i]) return 0; }
        if (px[i] < x0) x0 = px[i];
        if (px[i] > x1) x1 = px[i];
        if (py[i] < y0) y0 = py[i];
        if (py[i] > y1) y1 = py[i];
    }
    if (x0 < zx) x0 = zx;
    if (y0 < zy) y0 = zy;
    if (x1 > zx + zw) x1 = zx + zw;
    if (y1 > zy + zh) y1 = zy + zh;
    if (!(x1 > x0) || !(y1 > y0)) return 0;
    r->x0 = (LONG)floor(x0); r->y0 = (LONG)floor(y0);
    r->w = (LONG)ceil(x1) - r->x0; r->h = (LONG)ceil(y1) - r->y0;
    if (r->w < 1 || r->h < 1) return 0;
    la = (_LzLado *)malloc((n + 1) * sizeof(_LzLado));
    act = (LONG *)malloc((n + 1) * sizeof(LONG));
    cr = (_LzCruce *)malloc((n + 1) * sizeof(_LzCruce));
    acc = (LONG *)malloc((r->w + 1) * sizeof(LONG));
    r->c = (UBYTE *)calloc((size_t)r->w * r->h, 1);
    if (!la || !act || !cr || !acc || !r->c) { free(la); free(act); free(cr); free(acc); free(r->c); r->c = NULL; return 0; }
    for (ini = 0; ini < n; ini = j) {
        for (j = ini + 1; j < n && !(nuevo && (nuevo[j] & 1)); j++) ;
        for (i = ini; i < j; i++) {
            LONG q = i + 1 < j ? i + 1 : ini;
            _LzLado *e = &la[nl];
            if (py[i] == py[q]) continue;
            if (py[i] < py[q]) { e->x0 = px[i]; e->y0 = py[i]; e->x1 = px[q]; e->y1 = py[q]; e->dir = 1; }
            else { e->x0 = px[q]; e->y0 = py[q]; e->x1 = px[i]; e->y1 = py[i]; e->dir = -1; }
            if (e->y1 <= r->y0 || e->y0 >= r->y0 + r->h) continue;
            nl++;
        }
    }
    qsort(la, nl, sizeof(_LzLado), _lz_por_y);
    for (fila = 0; fila < r->h; fila++) {
        double fy = r->y0 + fila;
        LONG veces = LZ_SUB, peso = 256;
        int hay = 0;
        while (sig < nl && la[sig].y0 < fy + 1) act[na++] = sig++;
        for (i = 0, k = 0; i < na; i++) if (la[act[i]].y1 > fy) act[k++] = act[i];
        na = k;
        if (!na) continue;
        /* (todo vertical y de arriba abajo en esta fila: con una vez basta) */
        for (i = 0; i < na; i++) { _LzLado *e = &la[act[i]]; if (e->x0 != e->x1 || e->y0 > fy || e->y1 < fy + 1) break; }
        if (i == na) { veces = 1; peso = 256 * LZ_SUB; }
        memset(acc, 0, r->w * sizeof(LONG));
        for (s = 0; s < veces; s++) {
            LONG nc = 0;
            int v = 0;
            sy = fy + (s + 0.5) / veces;
            for (i = 0; i < na; i++) {
                _LzLado *e = &la[act[i]];
                _LzCruce c;
                if (e->y0 > sy || e->y1 <= sy) continue;
                c.x = (e->x0 == e->x1 ? e->x0 : e->x0 + (sy - e->y0) * (e->x1 - e->x0) / (e->y1 - e->y0)) - r->x0;
                c.dir = e->dir;
                for (j = nc++; j > 0 && cr[j - 1].x > c.x; j--) cr[j] = cr[j - 1];
                cr[j] = c;
            }
            for (i = 0; i + 1 < nc; i++) {
                v += cr[i].dir;
                if (parimpar ? (i & 1) == 0 : v != 0) { _lz_trozo(acc, r->w, cr[i].x, cr[i + 1].x, peso); hay = 1; }
            }
        }
        if (hay) for (i = 0; i < r->w; i++) {
            LONG v = (acc[i] * 255 + 2048) >> 12;
            r->c[(size_t)fila * r->w + i] = (UBYTE)(v > 255 ? 255 : v);
        }
    }
    free(la); free(act); free(cr); free(acc);
    return 1;
}

/* === Componer === */

/* Un punto con el modo del lienzo: el color r, g, b con alfa sa, y cuánto deja pasar el recorte */
static void _lz_componer_fino(_Lienzo *l, UBYTE *p, UBYTE *o, ULONG c, LONG sa, LONG clip) {
    LONG modo = l->e.modo, k;
    float a = sa / 255.0f, d = *o / 255.0f, fa, fb, oa, cl = clip / 255.0f, cb[3], cs[3], cp[3], f[3], bl[3];
    for (k = 0; k < 3; k++) {
        f[k] = (float)((l->fondo >> (16 - 8 * k)) & 255);
        cs[k] = ((c >> (16 - 8 * k)) & 255) / 255.0f;
        cp[k] = (p[k] - f[k] * (1 - d)) / 255.0f;         /* (con alfa previo) */
        if (cp[k] < 0) cp[k] = 0;
        if (cp[k] > d) cp[k] = d;
        cb[k] = d > 0 ? cp[k] / d : 0;
    }
    switch (modo) {
    case 0: fa = 1; fb = 1 - a; break;
    case 1: fa = d; fb = 0; break;
    case 2: fa = 1 - d; fb = 0; break;
    case 3: fa = d; fb = 1 - a; break;
    case 4: fa = 1 - d; fb = 1; break;
    case 5: fa = 0; fb = a; break;
    case 6: fa = 0; fb = 1 - a; break;
    case 7: fa = 1 - d; fb = a; break;
    case 8: fa = 1; fb = 1; break;
    case 9: fa = 1; fb = 0; break;
    case 10: fa = 1 - d; fb = 1 - a; break;
    default: fa = 1; fb = 1 - a; break;
    }
    if (modo >= 11) {
        /* (capas.c: 1 multiply, 2 screen, 3 overlay, 4 darken, 5 lighten, 6 color-dodge, 7 color-burn, 8 hard-light, 9 soft-light,
           10 difference, 11 exclusion, 12 hue, 13 saturation, 14 color, 15 luminosity) */
        _mez_color(modo - 10, cb, cs, bl);
        for (k = 0; k < 3; k++) cs[k] = (1 - d) * cs[k] + d * bl[k];
    }
    oa = a * fa + d * fb;
    if (oa > 1) oa = 1;
    if (clip < 255) oa = d + (oa - d) * cl;
    for (k = 0; k < 3; k++) {
        float v = cs[k] * a * fa + cp[k] * fb;
        if (clip < 255) v = cp[k] + (v - cp[k]) * cl;
        if (v > oa) v = oa;
        if (v < 0) v = 0;
        v = v * 255.0f + f[k] * (1 - oa) + 0.5f;
        p[k] = (UBYTE)(v > 255 ? 255 : v);
    }
    *o = l->solido ? 255 : (UBYTE)(oa * 255.0f + 0.5f);
}

static LONG _lz_div(LONG v) { return (v + 127) / 255; }

/* La mancha m, del color de f, en el lienzo (dx, dy: movida) */
static void _lz_poner_mancha(_Lienzo *l, _LzManto *m, LONG mx, LONG my, _LzFuente *f) {
    LONG modo = l->e.modo, todo = modo == 1 || modo == 2 || modo == 5 || modo == 7 || modo == 9;
    LONG x0 = m ? m->x0 + mx : 0, y0 = m ? m->y0 + my : 0, x1 = m ? x0 + m->w : 0, y1 = m ? y0 + m->h : 0, x, y, ga = l->e.alfa;
    LONG ax0 = x0 < 0 ? 0 : x0, ay0 = y0 < 0 ? 0 : y0, ax1 = x1 > l->bw ? l->bw : x1, ay1 = y1 > l->bh ? l->bh : y1;
    if (todo) { ax0 = 0; ay0 = 0; ax1 = l->bw; ay1 = l->bh; }
    if (ax0 >= ax1 || ay0 >= ay1) return;
    for (y = ay0; y < ay1; y++) {
        UBYTE *p = l->rgb + ((size_t)y * l->bw + ax0) * 3, *o = l->opaco + (size_t)y * l->bw + ax0;
        UBYTE *r = l->e.rec ? l->e.rec->m + (size_t)y * l->bw + ax0 : NULL;
        const UBYTE *q = m && y >= y0 && y < y1 ? m->c + (size_t)(y - y0) * m->w - x0 : NULL;
        for (x = ax0; x < ax1; x++, p += 3, o++) {
            LONG cl = r ? *r++ : 255, cu = q && x >= x0 && x < x1 ? q[x] : 0, sa;
            ULONG c;
            if (!cl || (!cu && !todo)) continue;
            c = cu ? _lz_color_en(f, x + 0.5, y + 0.5) : 0;
            sa = (LONG)(c >> 24);
            if (ga < 255) sa = _lz_div(sa * ga);
            if (cu < 255) sa = _lz_div(sa * cu);
            if (modo == 0) {
                LONG ia;
                if (cl < 255) sa = _lz_div(sa * cl);
                if (!sa) continue;
                if (sa == 255) { p[0] = (UBYTE)(c >> 16); p[1] = (UBYTE)(c >> 8); p[2] = (UBYTE)c; *o = 255; continue; }
                ia = 255 - sa;
                p[0] = (UBYTE)_lz_div(p[0] * ia + ((c >> 16) & 255) * sa);
                p[1] = (UBYTE)_lz_div(p[1] * ia + ((c >> 8) & 255) * sa);
                p[2] = (UBYTE)_lz_div(p[2] * ia + (c & 255) * sa);
                *o = (UBYTE)(sa + _lz_div(*o * ia));
                continue;
            }
            if (!sa && !todo) continue;
            _lz_componer_fino(l, p, o, c, sa, cl);
        }
    }
    _lz_marcar(l, ax0, ay0, ax1 - 1, ay1 - 1);
}

/* Una mancha borrosa (gaussiana por filas y por columnas) */
static void _lz_borrar_mancha(_LzManto *m, double sigma) {
    LONG n = (LONG)ceil(sigma * 3), i, j, k;
    float *g, s = 0, *t;
    if (n < 1) return;
    g = (float *)malloc((n + 1) * sizeof(float));
    t = (float *)malloc((size_t)m->w * m->h * sizeof(float));
    if (!g || !t) { free(g); free(t); return; }
    for (i = 0; i <= n; i++) { g[i] = (float)exp(-(double)i * i / (2 * sigma * sigma)); s += i ? 2 * g[i] : g[i]; }
    for (i = 0; i <= n; i++) g[i] /= s;
    for (j = 0; j < m->h; j++) {
        UBYTE *q = m->c + (size_t)j * m->w;
        float *d = t + (size_t)j * m->w;
        for (i = 0; i < m->w; i++) {
            float v = q[i] * g[0];
            for (k = 1; k <= n; k++) { if (i - k >= 0) v += q[i - k] * g[k]; if (i + k < m->w) v += q[i + k] * g[k]; }
            d[i] = v;
        }
    }
    for (j = 0; j < m->h; j++) for (i = 0; i < m->w; i++) {
        float v = t[(size_t)j * m->w + i] * g[0];
        for (k = 1; k <= n; k++) {
            if (j - k >= 0) v += t[(size_t)(j - k) * m->w + i] * g[k];
            if (j + k < m->h) v += t[(size_t)(j + k) * m->w + i] * g[k];
        }
        m->c[(size_t)j * m->w + i] = (UBYTE)(v + 0.5f);
    }
    free(g); free(t);
}

static int _lz_con_sombra(_Lienzo *l) {
    return (l->e.sombra >> 24) && (l->e.sdif > 0 || l->e.sox != 0 || l->e.soy != 0);
}

static void _lz_pintar(_Lienzo *l, double *px, double *py, UBYTE *nuevo, LONG n, int parimpar, _LzFuente *f);

/* ctx.filter. Cada cuenta: 1 y los 12 de su matriz de color; 2 y la opacidad; 3 y sigma; 4, dx, dy, sigma, rgb y alfa */
static const LONG _lz_fpasos[5] = {1, 13, 2, 2, 6};

/* El dibujo, en una imagen aparte; la imagen, filtrada; y ella, al lienzo, con su sombra, su alfa, su modo y su recorte */
static void _lz_pintar_filtrado(_Lienzo *l, double *px, double *py, UBYTE *nuevo, LONG n, int parimpar, _LzFuente *f) {
    _LzFiltro *fi = l->e.filtro;
    _LzManto m;
    _LzImagen *im = NULL;
    double mg = 1;
    LONG g, i, k, w, h, x, y, ga = l->e.alfa;
    for (i = 0; i < fi->n; i += _lz_fpasos[(LONG)fi->v[i]]) {
        double *v = fi->v + i;
        if (v[0] == 3) mg += ceil(v[1] * 3 / l->div);
        else if (v[0] == 4) mg += ceil((v[3] * 3 + (fabs(v[1]) > fabs(v[2]) ? fabs(v[1]) : fabs(v[2]))) / l->div);
    }
    g = mg > 800 ? 800 : (LONG)mg;
    l->e.filtro = NULL;
    if (_lz_mancha(px, py, nuevo, n, parimpar, -g, -g, l->bw + 2 * g, l->bh + 2 * g, &m)) {
        w = m.w + 2 * g; h = m.h + 2 * g;
        im = _lzi_nueva(w, h);
        if (im) {
            /* (las cuentas de capas.c toman un LONG: por debajo de 2 GB) */
            UBYTE *b = (UBYTE *)_BAJO_CALLOC((size_t)w * h * 4), *tmp = (UBYTE *)_BAJO_CALLOC(((size_t)w * h + w + h) * 4);
            if (b && tmp) {
                memset(b, 0, (size_t)w * h * 4);
                for (y = 0; y < m.h; y++) for (x = 0; x < m.w; x++) {
                    LONG cu = m.c[(size_t)y * m.w + x];
                    UBYTE *q = b + ((size_t)(y + g) * w + x + g) * 4;
                    ULONG c;
                    if (!cu) continue;
                    c = _lz_color_en(f, m.x0 + x + 0.5, m.y0 + y + 0.5);
                    q[0] = (UBYTE)(c >> 16); q[1] = (UBYTE)(c >> 8); q[2] = (UBYTE)c; q[3] = (UBYTE)_lz_div(_lz_div((LONG)(c >> 24) * cu) * ga);
                }
                for (i = 0; i < fi->n; i += _lz_fpasos[(LONG)fi->v[i]]) {
                    double *v = fi->v + i;
                    if (v[0] == 1) {
                        for (k = 0; k < 12; k++) capa_matriz_poner(k, (LONG)v[k + 1]);
                        capa_matriz((LONG)b, w * h);
                    } else if (v[0] == 2) {
                        for (k = 0; k < w * h; k++) b[4 * k + 3] = (UBYTE)(b[4 * k + 3] * v[1] + 0.5);
                    } else if (v[0] == 3) {
                        if (v[1] > 0) capa_borrosa((LONG)b, w, h, (LONG)tmp, (LONG)(v[1] * 100 / l->div));
                    } else
                        capa_proyectar((LONG)b, w, h, (LONG)tmp, (LONG)floor(v[1] / l->div + 0.5), (LONG)floor(v[2] / l->div + 0.5),
                                       (LONG)(v[3] * 100 / l->div), (LONG)v[4], (LONG)v[5]);
                }
                memcpy(im->p, b, (size_t)w * h * 4);
            }
            if (b) _BAJO_FREE(b);
            if (tmp) _BAJO_FREE(tmp);
        }
        free(m.c);
    }
    if (im) {
        double x0 = m.x0 - g, y0 = m.y0 - g, qx[4], qy[4];
        _LzFuente s;
        memset(&s, 0, sizeof(s));
        s.tipo = 5; s.im = im; s.sx1 = im->w; s.sy1 = im->h;
        s.inv[0] = 1; s.inv[3] = 1; s.inv[4] = -x0; s.inv[5] = -y0;
        qx[0] = qx[3] = x0; qx[1] = qx[2] = x0 + im->w; qy[0] = qy[1] = y0; qy[2] = qy[3] = y0 + im->h;
        l->e.alfa = 255;            /* (globalAlpha ya va en el dibujo: antes del filtro) */
        _lz_pintar(l, qx, qy, NULL, 4, 0, &s);
        l->e.alfa = ga;
        _lzi_soltar(im);
    } else _lz_pintar(l, px, py, nuevo, 0, parimpar, f);
    l->e.filtro = fi;
}

/* El camino, con su sombra */
static void _lz_pintar(_Lienzo *l, double *px, double *py, UBYTE *nuevo, LONG n, int parimpar, _LzFuente *f) {
    _LzManto m;
    LONG modo = l->e.modo;
    if (!l->rgb) return;
    if (l->e.filtro) { _lz_pintar_filtrado(l, px, py, nuevo, n, parimpar, f); return; }
    if (_lz_con_sombra(l)) {
        double sigma = l->e.sdif / 2 / l->div, sx = l->e.sox / l->div, sy = l->e.soy / l->div;
        LONG mg, ix = (LONG)floor(sx + 0.5), iy = (LONG)floor(sy + 0.5), i, j;
        _LzFuente s;
        _LzManto b;
        if (sigma > 150) sigma = 150;
        mg = (LONG)ceil(sigma * 3) + 1;
        if (_lz_mancha(px, py, nuevo, n, parimpar, -ix - mg, -iy - mg, l->bw + 2 * mg, l->bh + 2 * mg, &m)) {
            if (f->tipo || (f->c >> 24) < 255)
                for (j = 0; j < m.h; j++) for (i = 0; i < m.w; i++) {
                    UBYTE *q = m.c + (size_t)j * m.w + i;
                    if (*q) *q = (UBYTE)_lz_div(*q * (LONG)(_lz_color_en(f, m.x0 + i + 0.5, m.y0 + j + 0.5) >> 24));
                }
            memset(&s, 0, sizeof(s));
            s.c = l->e.sombra;
            if (sigma > 0) {
                b.x0 = m.x0 - mg; b.y0 = m.y0 - mg; b.w = m.w + 2 * mg; b.h = m.h + 2 * mg;
                b.c = (UBYTE *)calloc((size_t)b.w * b.h, 1);
                if (b.c) {
                    for (j = 0; j < m.h; j++) memcpy(b.c + (size_t)(j + mg) * b.w + mg, m.c + (size_t)j * m.w, m.w);
                    _lz_borrar_mancha(&b, sigma);
                    _lz_poner_mancha(l, &b, ix, iy, &s);
                    free(b.c);
                }
            } else _lz_poner_mancha(l, &m, ix, iy, &s);
            free(m.c);
        }
    }
    if (_lz_mancha(px, py, nuevo, n, parimpar, 0, 0, l->bw, l->bh, &m)) {
        _lz_poner_mancha(l, &m, 0, 0, f);
        free(m.c);
    } else if (modo == 1 || modo == 2 || modo == 5 || modo == 7 || modo == 9) _lz_poner_mancha(l, NULL, 0, 0, f);
}

/* === El trazo: cada tramo, unión y remate es un polígono, y todos juntos se llenan una vez === */

typedef struct { double *x, *y; UBYTE *nu; LONG n, cap; const double *m; } _LzTrazo;

static void _lzt_poli(_LzTrazo *t, const double *u, LONG n) {
    double ar = 0;
    LONG i;
    for (i = 0; i < n; i++) { LONG j = (i + 1) % n; ar += u[2 * i] * u[2 * j + 1] - u[2 * j] * u[2 * i + 1]; }
    if (ar == 0) return;
    if (t->n + n > t->cap) {
        LONG c = (t->n + n) * 2 + 64;
        double *a = (double *)realloc(t->x, c * sizeof(double)), *b;
        UBYTE *d;
        if (!a) return;
        t->x = a;
        b = (double *)realloc(t->y, c * sizeof(double));
        if (!b) return;
        t->y = b;
        d = (UBYTE *)realloc(t->nu, c);
        if (!d) return;
        t->nu = d; t->cap = c;
    }
    for (i = 0; i < n; i++) {
        LONG k = ar > 0 ? i : n - 1 - i;
        t->x[t->n] = t->m[0] * u[2 * k] + t->m[2] * u[2 * k + 1] + t->m[4];
        t->y[t->n] = t->m[1] * u[2 * k] + t->m[3] * u[2 * k + 1] + t->m[5];
        t->nu[t->n++] = i == 0;
    }
}
static void _lzt_disco(_LzTrazo *t, double x, double y, double r, double esc) {
    double u[256];
    LONG n = (LONG)(6 + sqrt(r * esc) * 8), i;
    if (n < 8) n = 8;
    if (n > 128) n = 128;
    for (i = 0; i < n; i++) { u[2 * i] = x + r * cos(2 * M_PI * i / n); u[2 * i + 1] = y + r * sin(2 * M_PI * i / n); }
    _lzt_poli(t, u, n);
}

/* El vértice i, si la línea casi no se dobla en él (una curva hecha de tramos): lo que se aparta de ella el borde del trazo, a
   medio camino entre los dos tramos. Así los tramos casan, sin huecos por fuera ni picos por dentro */
static int _lzt_liso(const double *v, LONG n, LONG i, int cerrada, double h, double *ox, double *oy) {
    const double *a, *b = v + 2 * i, *c;
    double dx, dy, ex, ey, q, r, dt;
    if (!cerrada && (i == 0 || i == n - 1)) {
        /* (la punta de un arco: su borde sale de la tangente y no de la cuerda. Los tramos de un arco miden lo mismo) */
        LONG j = i ? -2 : 2;
        double g;
        if (n < 3) return 0;
        a = b + j; c = a + j;
        dx = a[0] - b[0]; dy = a[1] - b[1]; ex = c[0] - a[0]; ey = c[1] - a[1];
        q = sqrt(dx * dx + dy * dy); r = sqrt(ex * ex + ey * ey);
        if (q == 0 || r == 0 || fabs(q - r) > q * 0.01) return 0;
        dx /= q; dy /= q; ex /= r; ey /= r;
        dt = dx * ex + dy * ey;
        if (dt < 0.9) return 0;
        g = -atan2(dx * ey - dy * ex, dt) / 2;
        ex = dx * cos(g) - dy * sin(g); ey = dx * sin(g) + dy * cos(g);
        if (i) { ex = -ex; ey = -ey; }
        *ox = -ey * h; *oy = ex * h;
        return 1;
    }
    a = v + 2 * ((i + n - 1) % n); c = v + 2 * ((i + 1) % n);
    dx = b[0] - a[0]; dy = b[1] - a[1]; ex = c[0] - b[0]; ey = c[1] - b[1];
    q = sqrt(dx * dx + dy * dy); r = sqrt(ex * ex + ey * ey);
    if (q == 0 || r == 0) return 0;
    dx /= q; dy /= q; ex /= r; ey /= r;
    dt = dx * ex + dy * ey;
    if (dt < 0.9) return 0;
    h /= sqrt(2 * (1 + dt));
    *ox = -(dy + ey) * h; *oy = (dx + ex) * h;
    return 1;
}

/* Una línea abierta o cerrada, sin rayas: v, sus puntos seguidos y distintos */
static void _lzt_linea(_LzTrazo *t, _LzEstado *e, const double *v, LONG n, int cerrada, double esc) {
    double h = e->grosor / 2, u[8];
    LONG i, seg = cerrada ? n : n - 1;
    if (n < 2) return;
    for (i = 0; i < seg; i++) {
        const double *a = v + 2 * i, *b = v + 2 * ((i + 1) % n), *c;
        double dx = b[0] - a[0], dy = b[1] - a[1], q = sqrt(dx * dx + dy * dy), nx, ny, ex, ey, r, nx2, ny2, cr, dt, s, ax, ay, bx, by;
        int liso;
        dx /= q; dy /= q; nx = -dy * h; ny = dx * h;
        ax = bx = nx; ay = by = ny;
        _lzt_liso(v, n, i, cerrada, h, &ax, &ay);
        liso = _lzt_liso(v, n, (i + 1) % n, cerrada, h, &bx, &by);
        u[0] = a[0] + ax; u[1] = a[1] + ay; u[2] = b[0] + bx; u[3] = b[1] + by;
        u[4] = b[0] - bx; u[5] = b[1] - by; u[6] = a[0] - ax; u[7] = a[1] - ay;
        if (!cerrada && e->cap == 2) {
            if (i == 0) { u[0] -= dx * h; u[1] -= dy * h; u[6] -= dx * h; u[7] -= dy * h; }
            if (i == seg - 1) { u[2] += dx * h; u[3] += dy * h; u[4] += dx * h; u[5] += dy * h; }
        }
        _lzt_poli(t, u, 4);
        if (!cerrada && i == seg - 1) break;
        if (liso) continue;
        /* la unión en b */
        c = v + 2 * ((i + 2) % n);
        ex = c[0] - b[0]; ey = c[1] - b[1]; r = sqrt(ex * ex + ey * ey);
        ex /= r; ey /= r;
        cr = dx * ey - dy * ex; dt = dx * ex + dy * ey;
        if (fabs(cr) < 1e-9 && dt > 0) continue;
        if (e->join == 1) { if (h * esc > 0.4) _lzt_disco(t, b[0], b[1], h, esc); continue; }
        s = cr > 0 ? -1 : 1;
        nx2 = -ey * h; ny2 = ex * h;
        u[0] = b[0]; u[1] = b[1]; u[2] = b[0] + s * nx; u[3] = b[1] + s * ny;
        if (e->join == 0 && 1 + dt > 1e-9 && 1 / sqrt((1 + dt) / 2) <= e->inglete) {
            u[4] = b[0] + s * (nx + nx2) / (1 + dt); u[5] = b[1] + s * (ny + ny2) / (1 + dt);
            u[6] = b[0] + s * nx2; u[7] = b[1] + s * ny2;
            _lzt_poli(t, u, 4);
        } else {
            u[4] = b[0] + s * nx2; u[5] = b[1] + s * ny2;
            _lzt_poli(t, u, 3);
        }
    }
    if (!cerrada && e->cap == 1) { _lzt_disco(t, v[0], v[1], h, esc); _lzt_disco(t, v[2 * n - 2], v[2 * n - 1], h, esc); }
}

/* Con rayas (setLineDash) */
static void _lzt_rayas(_LzTrazo *t, _LzEstado *e, const double *v, LONG n, int cerrada, double esc) {
    double total = 0, fase, queda, *w = (double *)malloc((n + 2) * 2 * sizeof(double));
    LONG i, k = 0, nw = 0, seg = cerrada ? n : n - 1, vueltas = 0;
    int pinta = 1;
    if (!w) return;
    for (i = 0; i < e->nraya; i++) total += e->raya[i];
    if (!(total > 0)) { free(w); _lzt_linea(t, e, v, n, cerrada, esc); return; }
    fase = fmod(e->raya0, total * (e->nraya & 1 ? 2 : 1));
    if (fase < 0) fase += total * (e->nraya & 1 ? 2 : 1);
    while (fase >= e->raya[k]) { fase -= e->raya[k]; k = (k + 1) % e->nraya; pinta = !pinta; if (++vueltas > 200) break; }
    queda = e->raya[k] - fase;
    w[0] = v[0]; w[1] = v[1]; nw = 1; vueltas = 0;
    for (i = 0; i < seg; i++) {
        const double *a = v + 2 * i, *b = v + 2 * ((i + 1) % n);
        double dx = b[0] - a[0], dy = b[1] - a[1], q = sqrt(dx * dx + dy * dy), va = 0;
        while (q - va > queda) {
            double x, y;
            va += queda;
            x = a[0] + dx * va / q; y = a[1] + dy * va / q;
            if (pinta) {
                if (nw && (w[2 * nw - 2] != x || w[2 * nw - 1] != y)) { w[2 * nw] = x; w[2 * nw + 1] = y; nw++; }
                if (nw >= 2) _lzt_linea(t, e, w, nw, 0, esc);
                else if (nw == 1 && e->cap && queda == 0) {
                    double z[4], h = 1e-4;
                    z[0] = x - dx / q * h; z[1] = y - dy / q * h; z[2] = x + dx / q * h; z[3] = y + dy / q * h;
                    _lzt_linea(t, e, z, 2, 0, esc);
                }
            }
            w[0] = x; w[1] = y; nw = 1;
            pinta = !pinta;
            k = (k + 1) % e->nraya;
            queda = e->raya[k];
            if (++vueltas > 20000) { free(w); return; }
        }
        queda -= q - va;
        if (pinta && (w[2 * nw - 2] != b[0] || w[2 * nw - 1] != b[1])) { w[2 * nw] = b[0]; w[2 * nw + 1] = b[1]; nw++; }
    }
    if (pinta && nw >= 2) _lzt_linea(t, e, w, nw, 0, esc);
    free(w);
}

/* El contorno del trazo del camino (px, py, en el lienzo): los polígonos, en t (hay que soltarlos) */
static void _lz_contorno(_Lienzo *l, double *px, double *py, UBYTE *nuevo, LONG n, _LzTrazo *t) {
    double inv[6], *v, esc = sqrt(fabs(l->m[0] * l->m[3] - l->m[1] * l->m[2]));
    LONG ini, fin, i, k;
    memset(t, 0, sizeof(*t));
    t->m = l->m;
    if (n < 2 || !_lz_inversa(l->m, inv)) return;
    v = (double *)malloc(n * 2 * sizeof(double));
    if (!v) return;
    for (ini = 0; ini < n; ini = fin) {
        int cerrada = 0;
        for (fin = ini + 1; fin < n && !(nuevo[fin] & 1); fin++) ;
        for (i = ini, k = 0; i < fin; i++) {
            double x = inv[0] * px[i] + inv[2] * py[i] + inv[4], y = inv[1] * px[i] + inv[3] * py[i] + inv[5];
            if (nuevo[i] & 2) cerrada = 1;
            if (k && fabs(v[2 * k - 2] - x) < 1e-7 && fabs(v[2 * k - 1] - y) < 1e-7) continue;
            v[2 * k] = x; v[2 * k + 1] = y; k++;
        }
        if (cerrada && k > 1 && fabs(v[0] - v[2 * k - 2]) < 1e-6 && fabs(v[1] - v[2 * k - 1]) < 1e-6) k--;
        if (k < 2) continue;
        if (l->e.nraya) _lzt_rayas(t, &l->e, v, k, cerrada, esc);
        else _lzt_linea(t, &l->e, v, k, cerrada, esc);
    }
    free(v);
}
static void _lzt_soltar(_LzTrazo *t) { free(t->x); free(t->y); free(t->nu); }

static void _lz_trazar(_Lienzo *l, double *px, double *py, UBYTE *nuevo, LONG n) {
    _LzTrazo t;
    _LzFuente f;
    if (!l->rgb || !_lz_fuente(l, 1, &f)) return;
    _lz_contorno(l, px, py, nuevo, n, &t);
    _lz_pintar(l, t.x, t.y, t.nu, t.n, 0, &f);
    _lzt_soltar(&t);
}

/* ¿Vale lo de siempre (rápido y sin suavizar)? */
static int _lz_simple(_Lienzo *l, int trazo) {
    return !_lz_fino && !l->e.rec && !l->e.filtro && !(trazo ? l->e.tp : l->e.rp) && !_lz_con_sombra(l) && !(trazo && l->e.nraya) &&
        (l->e.modo == 0 || (l->e.modo >= 3 && l->e.modo != 5 && l->e.modo != 7 && l->e.modo != 9 && l->e.modo < 22));
}

/* La caja x, y, w, h con la matriz de ahora, en px y py */
static void _lz_cuatro(_Lienzo *l, double x, double y, double w, double h, double *px, double *py) {
    _lz_punto_m(l, x, y, &px[0], &py[0]); _lz_punto_m(l, x + w, y, &px[1], &py[1]);
    _lz_punto_m(l, x + w, y + h, &px[2], &py[2]); _lz_punto_m(l, x, y + h, &px[3], &py[3]);
}

static void _lz_llenar_caja(_Lienzo *l, double x, double y, double w, double h) {
    double px[4], py[4];
    _LzFuente f;
    if (!l->rgb || w == 0 || h == 0) return;
    if (_lz_simple(l, 0)) { _lz_fill_rect(l, x, y, w, h); return; }
    if (!_lz_fuente(l, 0, &f)) return;
    _lz_cuatro(l, x, y, w, h, px, py);
    _lz_pintar(l, px, py, NULL, 4, 0, &f);
}

/* clearRect: lo del recorte y con los bordes suavizados */
static void _lz_vaciar_caja(_Lienzo *l, double x, double y, double w, double h) {
    double px[4], py[4];
    _LzManto m;
    LONG i, j, k;
    if (!l->rgb || w == 0 || h == 0) return;
    if (!_lz_fino && !l->e.rec) { _lz_clear_rect(l, x, y, w, h); return; }
    _lz_cuatro(l, x, y, w, h, px, py);
    if (!_lz_mancha(px, py, NULL, 4, 0, 0, 0, l->bw, l->bh, &m)) return;
    for (j = 0; j < m.h; j++) {
        size_t en = (size_t)(m.y0 + j) * l->bw + m.x0;
        for (i = 0; i < m.w; i++) {
            LONG c = m.c[(size_t)j * m.w + i], f;
            if (l->e.rec) c = _lz_div(c * l->e.rec->m[en + i]);
            if (!c) continue;
            for (k = 0; k < 3; k++) {
                f = (l->fondo >> (16 - 8 * k)) & 255;
                l->rgb[(en + i) * 3 + k] = (UBYTE)_lz_div(l->rgb[(en + i) * 3 + k] * (255 - c) + f * c);
            }
            if (!l->solido) l->opaco[en + i] = (UBYTE)_lz_div(l->opaco[en + i] * (255 - c));
        }
    }
    _lz_marcar(l, m.x0, m.y0, m.x0 + m.w - 1, m.y0 + m.h - 1);
    free(m.c);
}

static void _lz_llenar(_Lienzo *l, int parimpar) {
    _LzFuente f;
    if (!l->rgb) return;
    if (_lz_simple(l, 0)) { _lz_fill(l); return; }
    if (_lz_fuente(l, 0, &f)) _lz_pintar(l, l->px, l->py, l->nuevo, l->n, parimpar, &f);
}

/* clip(): el recorte de antes por lo que tapa el camino */
static void _lz_recortar(_Lienzo *l, int parimpar) {
    size_t n = (size_t)l->bw * l->bh, i;
    _LzRecorte *r;
    _LzManto m;
    LONG j, k;
    if (!l->rgb) return;
    r = (_LzRecorte *)calloc(1, sizeof(_LzRecorte) + n);
    if (!r) return;
    r->refs = 1;
    if (_lz_mancha(l->px, l->py, l->nuevo, l->n, parimpar, 0, 0, l->bw, l->bh, &m)) {
        for (j = 0; j < m.h; j++) for (k = 0; k < m.w; k++) {
            i = (size_t)(m.y0 + j) * l->bw + m.x0 + k;
            r->m[i] = l->e.rec ? (UBYTE)_lz_div(m.c[(size_t)j * m.w + k] * l->e.rec->m[i]) : m.c[(size_t)j * m.w + k];
        }
        free(m.c);
    }
    _lzr_soltar(l->e.rec);
    l->e.rec = r;
}

/* ¿Está el punto (del lienzo) dentro? En el borde, también */
static int _lz_dentro(double *px, double *py, UBYTE *nuevo, LONG n, int parimpar, double x, double y) {
    LONG ini, fin, i;
    int v = 0;
    for (ini = 0; ini < n; ini = fin) {
        for (fin = ini + 1; fin < n && !(nuevo[fin] & 1); fin++) ;
        for (i = ini; i < fin; i++) {
            LONG j = i + 1 < fin ? i + 1 : ini;
            double x0 = px[i], y0 = py[i], x1 = px[j], y1 = py[j], c = (x1 - x0) * (y - y0) - (x - x0) * (y1 - y0);
            if (fabs(c) < 1e-9 && x >= (x0 < x1 ? x0 : x1) && x <= (x0 > x1 ? x0 : x1) && y >= (y0 < y1 ? y0 : y1) && y <= (y0 > y1 ? y0 : y1)) return 1;
            if (y0 <= y && y1 > y) { if (c > 0) v++; }
            else if (y1 <= y && y0 > y) { if (c < 0) v--; }
        }
    }
    return parimpar ? v & 1 : v != 0;
}

/* La imagen im (el trozo sx, sy, sw, sh) en la caja dx, dy, dw, dh */
static void _lz_dibujar(_Lienzo *l, _LzImagen *im, double sx, double sy, double sw, double sh, double dx, double dy, double dw, double dh) {
    double px[4], py[4], m[6], k[6], ex, ey;
    _LzFuente f;
    _LzImagen *menor = NULL;
    if (!l->rgb || !im || sw == 0 || sh == 0 || dw == 0 || dh == 0) return;
    if (sw < 0) { sx += sw; sw = -sw; }
    if (sh < 0) { sy += sh; sh = -sh; }
    if (dw < 0) { dx += dw; dw = -dw; }
    if (dh < 0) { dy += dh; dh = -dh; }
    /* (lo que se sale de la imagen no se pinta, y su sitio se encoge con ello) */
    if (sx < 0) { dx += -sx * dw / sw; dw += sx * dw / sw; sw += sx; sx = 0; }
    if (sy < 0) { dy += -sy * dh / sh; dh += sy * dh / sh; sh += sy; sy = 0; }
    if (sx + sw > im->w) { dw = dw * (im->w - sx) / sw; sw = im->w - sx; }
    if (sy + sh > im->h) { dh = dh * (im->h - sy) / sh; sh = im->h - sy; }
    if (!(sw > 0 && sh > 0 && dw > 0 && dh > 0)) return;
    memset(&f, 0, sizeof(f));
    f.tipo = 5; f.im = im; f.suave = l->e.suave;
    f.sx0 = sx; f.sy0 = sy; f.sx1 = sx + sw; f.sy1 = sy + sh;
    k[0] = dw / sw; k[1] = 0; k[2] = 0; k[3] = dh / sh; k[4] = dx - sx * k[0]; k[5] = dy - sy * k[3];
    _lz_por(l->m, k, m);
    ex = sqrt(m[0] * m[0] + m[1] * m[1]); ey = sqrt(m[2] * m[2] + m[3] * m[3]);
    if (f.suave && (ex < 0.6 || ey < 0.6) && ex > 0 && ey > 0) {
        /* muy reducida: primero, el promedio de cada bloque */
        LONG a = (LONG)(1 / ex + 0.5), b = (LONG)(1 / ey + 0.5), x0 = (LONG)floor(sx), y0 = (LONG)floor(sy);
        LONG x1 = (LONG)ceil(sx + sw), y1 = (LONG)ceil(sy + sh), x, y, i, j;
        if (a < 1) a = 1;
        if (b < 1) b = 1;
        menor = _lzi_nueva((x1 - x0 + a - 1) / a, (y1 - y0 + b - 1) / b);
        if (menor) {
            for (y = 0; y < menor->h; y++) for (x = 0; x < menor->w; x++) {
                float s[4] = {0, 0, 0, 0};
                LONG c = 0;
                UBYTE *q = menor->p + ((size_t)y * menor->w + x) * 4;
                for (j = y0 + y * b; j < y0 + (y + 1) * b && j < y1; j++)
                    for (i = x0 + x * a; i < x0 + (x + 1) * a && i < x1; i++) { _lz_uno(im, i, j, 1, s); c++; }
                if (s[3] > 0) { q[0] = (UBYTE)(s[0] / s[3] + 0.5f); q[1] = (UBYTE)(s[1] / s[3] + 0.5f); q[2] = (UBYTE)(s[2] / s[3] + 0.5f); q[3] = (UBYTE)(s[3] / c + 0.5f); }
            }
            f.im = menor;
            f.sx0 = (sx - x0) / a; f.sy0 = (sy - y0) / b; f.sx1 = (sx + sw - x0) / a; f.sy1 = (sy + sh - y0) / b;
            k[0] = dw / (f.sx1 - f.sx0); k[3] = dh / (f.sy1 - f.sy0); k[4] = dx - f.sx0 * k[0]; k[5] = dy - f.sy0 * k[3];
            _lz_por(l->m, k, m);
        }
    }
    if (_lz_inversa(m, f.inv)) {
        _lz_cuatro(l, dx, dy, dw, dh, px, py);
        _lz_pintar(l, px, py, NULL, 4, 0, &f);
    }
    _lzi_soltar(menor);
}

/* Lo que hay en el lienzo, como imagen */
static _LzImagen *_lz_imagen(_Lienzo *l) {
    _LzImagen *r = _lzi_nueva(l->w, l->h);
    LONG x, y, k;
    if (!r || !l->rgb) return r;
    for (y = 0; y < l->h; y++) for (x = 0; x < l->w; x++) {
        size_t en = (size_t)(y / l->div) * l->bw + x / l->div;
        UBYTE *q = r->p + ((size_t)y * r->w + x) * 4, *p = l->rgb + en * 3;
        LONG a = l->opaco[en];
        if (!a) continue;
        for (k = 0; k < 3; k++) {
            LONG c = (p[k] * 255 - (LONG)((l->fondo >> (16 - 8 * k)) & 255) * (255 - a) + a / 2) / a;
            q[k] = (UBYTE)(c < 0 ? 0 : c > 255 ? 255 : c);
        }
        q[3] = (UBYTE)a;
    }
    return r;
}

/* arcTo: el arco de radio r entre las rectas (el punto de ahora, x1 y1) y (x1 y1, x2 y2) */
static void _lz_arco_a(_Lienzo *l, double x1, double y1, double x2, double y2, double r) {
    double inv[6], x0, y0, ax, ay, bx, by, la, lb, cr, dt, ang, d, cx, cy, tx, ty, a0, a1;
    if (l->n == 0) { _lz_move(l, x1, y1); return; }
    if (!_lz_inversa(l->m, inv)) return;
    x0 = inv[0] * l->px[l->n - 1] + inv[2] * l->py[l->n - 1] + inv[4];
    y0 = inv[1] * l->px[l->n - 1] + inv[3] * l->py[l->n - 1] + inv[5];
    ax = x0 - x1; ay = y0 - y1; bx = x2 - x1; by = y2 - y1;
    la = sqrt(ax * ax + ay * ay); lb = sqrt(bx * bx + by * by);
    if (la < 1e-9 || lb < 1e-9 || r == 0) { _lz_line(l, x1, y1); return; }
    ax /= la; ay /= la; bx /= lb; by /= lb;
    cr = ax * by - ay * bx; dt = ax * bx + ay * by;
    if (fabs(cr) < 1e-9) { _lz_line(l, x1, y1); return; }
    ang = acos(dt < -1 ? -1 : dt > 1 ? 1 : dt) / 2;
    d = r / tan(ang);
    tx = x1 + ax * d; ty = y1 + ay * d;
    /* el centro, en perpendicular a la primera recta, del lado de la segunda */
    if (cr > 0) { cx = tx - ay * r; cy = ty + ax * r; } else { cx = tx + ay * r; cy = ty - ax * r; }
    a0 = atan2(ty - cy, tx - cx);
    a1 = atan2(y1 + by * d - cy, x1 + bx * d - cx);
    _lz_line(l, tx, ty);
    _lz_arc(l, cx, cy, r, r, a0, a1, cr > 0);
}
