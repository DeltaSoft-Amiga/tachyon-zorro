/* lienzo_js.c: CanvasRenderingContext2D para el JavaScript de la página (lo incluye src_c/tachyon.c; el dibujo, en lo básico de
   allí y en src_c/lienzo.c). Lo que pide texto, imágenes de la página o Path2D lo prepara el preludio. */

static JSClassID _lzi_clase, _lzp_clase, _lzq_clase;      /* una imagen, CanvasGradient y CanvasPattern */
static _LzPintura *_lzp_de(JSValueConst v) {
    _LzPintura *p = (_LzPintura *)JS_GetOpaque(v, _lzp_clase);
    return p ? p : (_LzPintura *)JS_GetOpaque(v, _lzq_clase);
}
static void _lzi_finalizar(JSRuntime *rt, JSValue v) { _lzi_soltar((_LzImagen *)JS_GetOpaque(v, _lzi_clase)); }
static void _lzp_finalizar(JSRuntime *rt, JSValue v) {
    _LzPintura *p = _lzp_de(v);
    if (p) { p->obj = NULL; _lzp_soltar(p); }
}

/* new DOMException(texto, nombre), lanzada */
static JSValue _lz_error(JSContext *ctx, const char *nombre, const char *texto) {
    JSValue g = JS_GetGlobalObject(ctx), c = JS_GetPropertyStr(ctx, g, "DOMException"), a[2], e;
    a[0] = JS_NewString(ctx, texto); a[1] = JS_NewString(ctx, nombre);
    e = JS_CallConstructor(ctx, c, 2, (JSValueConst *)a);
    JS_FreeValue(ctx, a[0]); JS_FreeValue(ctx, a[1]); JS_FreeValue(ctx, c); JS_FreeValue(ctx, g);
    if (JS_IsException(e)) return e;
    return JS_Throw(ctx, e);
}

/* Los n primeros números: -1, falta alguno o no se puede (ya lanzado); 0, alguno no es finito (la llamada no hace nada) */
static int _lz_numeros(JSContext *ctx, int argc, JSValueConst *argv, int n, double *v) {
    int i, bien = 1;
    if (argc < n) { JS_ThrowTypeError(ctx, "%d arguments required, but only %d present.", n, argc); return -1; }
    for (i = 0; i < n; i++) {
        if (JS_ToFloat64(ctx, &v[i], argv[i])) return -1;
        if (!(v[i] - v[i] == 0)) bien = 0;
    }
    return bien;
}
#define _LZ_N(n) double v[n]; int _hay; _LZ_ESTE; _hay = _lz_numeros(ctx, argc, argv, n, v); \
    if (_hay < 0) return JS_EXCEPTION; if (!_hay) return JS_UNDEFINED

static JSValue _lz_fillRect(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(4); _lz_llenar_caja(l, v[0], v[1], v[2], v[3]); return JS_UNDEFINED;
}
static JSValue _lz_clearRect(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(4); _lz_vaciar_caja(l, v[0], v[1], v[2], v[3]); return JS_UNDEFINED;
}
static JSValue _lz_strokeRect(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    double px[5], py[5];
    UBYTE nu[5] = {1, 0, 0, 0, 2};
    _LZ_N(4);
    if (v[2] == 0 && v[3] == 0) return JS_UNDEFINED;
    _lz_cuatro(l, v[0], v[1], v[2], v[3], px, py);
    px[4] = px[0]; py[4] = py[0];
    if (v[2] == 0 || v[3] == 0) { px[1] = px[2]; py[1] = py[2]; px[2] = px[0]; py[2] = py[0]; nu[2] = 2; _lz_trazar(l, px, py, nu, 3); return JS_UNDEFINED; }
    if (_lz_simple(l, 1)) {
        double *ax = l->px, *ay = l->py; UBYTE *an = l->nuevo; LONG n = l->n;
        l->px = px; l->py = py; l->nuevo = nu; l->n = 5;
        _lz_stroke(l);
        l->px = ax; l->py = ay; l->nuevo = an; l->n = n;
        return JS_UNDEFINED;
    }
    _lz_trazar(l, px, py, nu, 5);
    return JS_UNDEFINED;
}
static JSValue _lz_beginPath(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; _lz_begin(l); return JS_UNDEFINED;
}
static JSValue _lz_moveTo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(2); _lz_move(l, v[0], v[1]); return JS_UNDEFINED;
}
static JSValue _lz_lineTo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(2); _lz_line(l, v[0], v[1]); return JS_UNDEFINED;
}
static JSValue _lz_closePath(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; _lz_close(l); return JS_UNDEFINED;
}
static JSValue _lz_rect_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(4);
    _lz_move(l, v[0], v[1]); _lz_line(l, v[0] + v[2], v[1]); _lz_line(l, v[0] + v[2], v[1] + v[3]); _lz_line(l, v[0], v[1] + v[3]);
    _lz_close(l);
    return JS_UNDEFINED;
}
static JSValue _lz_arc_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(5);
    if (v[2] < 0) return _lz_error(ctx, "IndexSizeError", "The radius provided is negative.");
    _lz_elipse(l, v[0], v[1], v[2], v[2], 0, v[3], v[4], argc > 5 && JS_ToBool(ctx, argv[5]));
    return JS_UNDEFINED;
}
static JSValue _lz_ellipse_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(7);
    if (v[2] < 0 || v[3] < 0) return _lz_error(ctx, "IndexSizeError", "The radius provided is negative.");
    _lz_elipse(l, v[0], v[1], v[2], v[3], v[4], v[5], v[6], argc > 7 && JS_ToBool(ctx, argv[7]));
    return JS_UNDEFINED;
}
static JSValue _lz_quadratic(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(4); _lz_bezier(l, v[0], v[1], v[0], v[1], v[2], v[3], 1); return JS_UNDEFINED;
}
static JSValue _lz_bezier_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(6); _lz_bezier(l, v[0], v[1], v[2], v[3], v[4], v[5], 0); return JS_UNDEFINED;
}
static JSValue _lz_arcTo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(5);
    if (v[4] < 0) return _lz_error(ctx, "IndexSizeError", "The radius provided is negative.");
    _lz_arco_a(l, v[0], v[1], v[2], v[3], v[4]);
    return JS_UNDEFINED;
}

/* fill, stroke, clip, isPointInPath e isPointInStroke. Con un Path2D o la regla mal escrita, por __con(cuál, argumentos) del preludio */
static JSValue _lz_con(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int que) {
    JSValue f = JS_GetPropertyStr(ctx, this_val, "__con"), a[7], r;
    int i, n = argc > 6 ? 6 : argc;
    a[0] = JS_NewInt32(ctx, que);
    for (i = 0; i < n; i++) a[i + 1] = JS_DupValue(ctx, argv[i]);
    r = JS_Call(ctx, f, this_val, n + 1, (JSValueConst *)a);
    for (i = 0; i <= n; i++) JS_FreeValue(ctx, a[i]);
    JS_FreeValue(ctx, f);
    return r;
}
static JSValue _lz_hacer(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int que) {
    int pi = 0, r;
    double v[2];
    _LZ_ESTE;
    /* (desde el preludio, la regla ya mirada: true, evenodd) */
    if (que >= 3) {
        if (argc < 2 || JS_IsObject(argv[0]) || (argc > 2 && !JS_IsBool(argv[2]))) return _lz_con(ctx, this_val, argc, argv, que);
        r = _lz_numeros(ctx, argc, argv, 2, v);
        if (r < 0) return JS_EXCEPTION;
        if (!r || !l->rgb) return JS_FALSE;
        if (argc > 2) pi = JS_ToBool(ctx, argv[2]);
        if (que == 3) return JS_NewBool(ctx, _lz_dentro(l->px, l->py, l->nuevo, l->n, pi, v[0] / l->div, v[1] / l->div));
        {
            _LzTrazo t;
            _lz_contorno(l, l->px, l->py, l->nuevo, l->n, &t);
            r = _lz_dentro(t.x, t.y, t.nu, t.n, 0, v[0] / l->div, v[1] / l->div);
            _lzt_soltar(&t);
        }
        return JS_NewBool(ctx, r);
    }
    if (argc > 0) {
        if (!JS_IsBool(argv[0])) return _lz_con(ctx, this_val, argc, argv, que);
        pi = JS_ToBool(ctx, argv[0]);
    }
    if (que == 0) _lz_llenar(l, pi);
    else if (que == 1) { if (_lz_simple(l, 1)) _lz_stroke(l); else _lz_trazar(l, l->px, l->py, l->nuevo, l->n); }
    else _lz_recortar(l, pi);
    return JS_UNDEFINED;
}
/* __guarda() aparta el camino y __repone() lo devuelve (fill(Path2D) y fillText no lo tocan) */
static void _lz_apartar(_Lienzo *l, int vuelve) {
    if (!vuelve && !l->hayap) {
        l->ax = l->px; l->ay = l->py; l->an = l->nuevo; l->apn = l->n; l->apc = l->cap; l->hayap = 1;
        l->px = l->py = NULL; l->nuevo = NULL; l->n = l->cap = 0;
    } else if (vuelve && l->hayap) {
        free(l->px); free(l->py); free(l->nuevo);
        l->px = l->ax; l->py = l->ay; l->nuevo = l->an; l->n = l->apn; l->cap = l->apc; l->hayap = 0;
        l->ax = l->ay = NULL; l->an = NULL;
    }
}
static JSValue _lz_aparta(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int vuelve) {
    _LZ_ESTE;
    _lz_apartar(l, vuelve);
    return JS_UNDEFINED;
}

static JSValue _lz_transform_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(6); _lz_transform(l, v[0], v[1], v[2], v[3], v[4], v[5]); return JS_UNDEFINED;
}
static JSValue _lz_scale(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(2); _lz_transform(l, v[0], 0, 0, v[1], 0, 0); return JS_UNDEFINED;
}
static JSValue _lz_translate(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(2); _lz_transform(l, 1, 0, 0, 1, v[0], v[1]); return JS_UNDEFINED;
}
static JSValue _lz_rotate(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_N(1); { double c = cos(v[0]), s = sin(v[0]); _lz_transform(l, c, s, -s, c, 0, 0); } return JS_UNDEFINED;
}
static JSValue _lz_resetTransform(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; _lz_set_transform(l, 1, 0, 0, 1, 0, 0); return JS_UNDEFINED;
}
/* a, b, c, d, e y f de un DOMMatrix o de {a: 1...} (m11, m12... si no están). 0: ya lanzado; -1: alguno no es finito */
static int _lz_de_matriz(JSContext *ctx, JSValueConst o, double *m) {
    static const char *n[6] = {"a", "b", "c", "d", "e", "f"}, *n2[6] = {"m11", "m12", "m21", "m22", "m41", "m42"};
    int i, bien = 1;
    m[0] = m[3] = 1; m[1] = m[2] = m[4] = m[5] = 0;
    if (!JS_IsObject(o)) return 1;
    for (i = 0; i < 6; i++) {
        JSValue x = JS_GetPropertyStr(ctx, o, n[i]), z = JS_GetPropertyStr(ctx, o, n2[i]);
        if (JS_IsUndefined(x)) { x = z; z = JS_UNDEFINED; }
        if (JS_IsNumber(x) && JS_IsNumber(z)) {
            /* (a y m11 a la vez: iguales o es un error) */
            double p, q;
            JS_ToFloat64(ctx, &p, x); JS_ToFloat64(ctx, &q, z);
            if (p != q && (p == p || q == q)) { JS_FreeValue(ctx, x); JS_FreeValue(ctx, z); JS_ThrowTypeError(ctx, "The %s and %s values are different.", n[i], n2[i]); return 0; }
        }
        JS_FreeValue(ctx, z);
        if (JS_IsException(x)) return 0;
        if (!JS_IsUndefined(x)) {
            if (JS_ToFloat64(ctx, &m[i], x)) { JS_FreeValue(ctx, x); return 0; }
            if (!(m[i] - m[i] == 0)) bien = -1;
        }
        JS_FreeValue(ctx, x);
    }
    return bien;
}
static JSValue _lz_setTransform(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    double m[6];
    int r;
    _LZ_ESTE;
    if (argc == 0 || JS_IsObject(argv[0]) || JS_IsUndefined(argv[0]) || JS_IsNull(argv[0])) {
        if (argc >= 2) return JS_ThrowTypeError(ctx, "setTransform: bad arguments");
        r = argc ? _lz_de_matriz(ctx, argv[0], m) : _lz_de_matriz(ctx, JS_UNDEFINED, m);
        if (!r) return JS_EXCEPTION;
    } else {
        r = _lz_numeros(ctx, argc, argv, 6, m);
        if (r < 0) return JS_EXCEPTION;
        if (!r) return JS_UNDEFINED;
    }
    if (r > 0) _lz_set_transform(l, m[0], m[1], m[2], m[3], m[4], m[5]);
    return JS_UNDEFINED;
}
static JSValue _lz_lista(JSContext *ctx, const double *v, int n) {
    JSValue a = JS_NewArray(ctx);
    int i;
    for (i = 0; i < n; i++) JS_SetPropertyUint32(ctx, a, i, JS_NewFloat64(ctx, v[i]));
    return a;
}
static JSValue _lz_m_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; return _lz_lista(ctx, l->e.mu, 6);
}
static JSValue _lz_save_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; _lz_save(l); return JS_UNDEFINED;
}
static JSValue _lz_restore_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; _lz_restore(l); return JS_UNDEFINED;
}
/* __tam(ancho, alto): canvas.width/height y reset() (el preludio) */
static JSValue _lz_tam_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; _lz_tam(l, (LONG)_LZ_A(0), (LONG)_LZ_A(1)); return JS_UNDEFINED;
}

static JSValue _lz_solido_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; l->solido = 1; l->fondo = 0; _lz_tam(l, l->w0, l->h0); return JS_UNDEFINED;
}

static JSValue _lz_color_js(JSContext *ctx, ULONG c) {
    char b[48];
    LONG a = (LONG)(c >> 24), k;
    if (a == 255) sprintf(b, "#%02lx%02lx%02lx", (unsigned long)((c >> 16) & 255), (unsigned long)((c >> 8) & 255), (unsigned long)(c & 255));
    else {
        /* (el alfa, con dos cifras si vuelven a dar el mismo; si no, con tres: CSSOM) */
        k = (a * 100 + 127) / 255;
        if ((k * 255 + 50) / 100 == a) k *= 10; else k = (a * 1000 + 127) / 255;
        sprintf(b, "rgba(%ld, %ld, %ld, 0.%03ld", (long)((c >> 16) & 255), (long)((c >> 8) & 255), (long)(c & 255), (long)k);
        k = (LONG)strlen(b);
        while (b[k - 1] == '0' && b[k - 2] != ' ') k--;
        if (b[k - 1] == '.') k--;
        b[k] = ')'; b[k + 1] = 0;
    }
    return JS_NewString(ctx, b);
}
/* Un color de texto; 0: no lo es */
static int _lz_lee_color(_Lienzo *l, const char *t, ULONG *c) {
    ULONG a = _lz_color(l, t, 0x01020304UL);
    if (a == 0x01020304UL && _lz_leer_color(t, 0x05060708UL) == 0x05060708UL) return 0;
    *c = a;
    return 1;
}
static int _lz_sin_caso(const char *a, const char *b) {
    for (; *a && *b; a++, b++) if ((*a >= 'A' && *a <= 'Z' ? *a + 32 : *a) != *b) return 1;
    return *a != *b;
}
/* fillStyle (0), strokeStyle (1) y shadowColor (2): un texto de color, o un degradado o un patrón */
static JSValue _lz_estilo_get(JSContext *ctx, JSValueConst this_val, int magic) {
    _LzPintura *p;
    _LZ_ESTE;
    p = magic == 0 ? l->e.rp : magic == 1 ? l->e.tp : NULL;
    if (p) {
        JSValue o;
        if (p->obj) return JS_DupValue(ctx, JS_MKPTR(JS_TAG_OBJECT, p->obj));
        o = JS_NewObjectClass(ctx, p->tipo == 4 ? _lzq_clase : _lzp_clase);
        if (!JS_IsException(o)) { p->refs++; p->obj = JS_VALUE_GET_PTR(o); JS_SetOpaque(o, p); }
        return o;
    }
    return _lz_color_js(ctx, magic == 0 ? l->e.relleno : magic == 1 ? l->e.trazo : l->e.sombra);
}
static JSValue _lz_estilo_set(JSContext *ctx, JSValueConst this_val, JSValueConst v, int magic) {
    const char *t;
    ULONG c;
    _LzPintura *p = NULL, **q;
    _LZ_ESTE;
    q = magic ? &l->e.tp : &l->e.rp;
    if (magic < 2 && JS_IsObject(v)) p = _lzp_de(v);
    if (p) { p->refs++; _lzp_soltar(*q); *q = p; return JS_UNDEFINED; }
    t = JS_ToCString(ctx, v);
    if (!t) return JS_EXCEPTION;
    if (!_lz_sin_caso(t, "currentcolor")) {
        /* (el del elemento: lo sabe el preludio) */
        JSValue f = JS_GetPropertyStr(ctx, this_val, "__suColor"), r = JS_Call(ctx, f, this_val, 0, NULL);
        JS_FreeValue(ctx, f); JS_FreeCString(ctx, t);
        t = JS_ToCString(ctx, r); JS_FreeValue(ctx, r);
        if (!t) return JS_EXCEPTION;
    }
    if (_lz_lee_color(l, t, &c)) {
        if (magic == 2) l->e.sombra = c;
        else { _lzp_soltar(*q); *q = NULL; if (magic) l->e.trazo = c; else l->e.relleno = c; }
    }
    JS_FreeCString(ctx, t);
    return JS_UNDEFINED;
}
/* globalCompositeOperation: uno de _lz_modos (otro texto no lo cambia); lineCap y lineJoin, igual */
static const char *_lz_remates[] = {"butt", "round", "square", NULL}, *_lz_uniones[] = {"miter", "round", "bevel", NULL};
static JSValue _lz_modo_get(JSContext *ctx, JSValueConst this_val, int magic) {
    _LZ_ESTE;
    return JS_NewString(ctx, magic == 0 ? _lz_modos[l->e.modo] : magic == 1 ? _lz_remates[l->e.cap] : _lz_uniones[l->e.join]);
}
static JSValue _lz_modo_set(JSContext *ctx, JSValueConst this_val, JSValueConst v, int magic) {
    const char *t, **n = magic == 0 ? _lz_modos : magic == 1 ? _lz_remates : _lz_uniones;
    LONG i;
    size_t largo;
    _LZ_ESTE;
    t = JS_ToCStringLen(ctx, &largo, v);
    if (!t) return JS_EXCEPTION;
    for (i = 0; n[i]; i++) if (!strcmp(t, n[i]) && strlen(t) == largo) { if (magic == 0) l->e.modo = i; else if (magic == 1) l->e.cap = i; else l->e.join = i; break; }
    JS_FreeCString(ctx, t);
    return JS_UNDEFINED;
}

/* lineWidth (0), globalAlpha (1), el tamaño del lienzo, __w (2) y __h (3), solo de leer; miterLimit (4), lineDashOffset (5),
   shadowBlur (6), shadowOffsetX (7) y shadowOffsetY (8); imageSmoothingEnabled (9) */
static JSValue _lz_num_get(JSContext *ctx, JSValueConst this_val, int magic) {
    double d = 0;
    _LZ_ESTE;
    switch (magic) {
    case 0: d = l->e.grosor; break;
    case 1: d = l->e.alfad; break;
    case 2: return JS_NewInt32(ctx, l->w0);
    case 3: return JS_NewInt32(ctx, l->h0);
    case 4: d = l->e.inglete; break;
    case 5: d = l->e.raya0; break;
    case 6: d = l->e.sdif; break;
    case 7: d = l->e.sox; break;
    case 8: d = l->e.soy; break;
    case 9: return JS_NewBool(ctx, l->e.suave != 0);
    }
    return JS_NewFloat64(ctx, d);
}
static JSValue _lz_num_set(JSContext *ctx, JSValueConst this_val, JSValueConst v, int magic) {
    double d = 0;
    _LZ_ESTE;
    if (magic == 9) { l->e.suave = JS_ToBool(ctx, v) != 0; return JS_UNDEFINED; }
    if (JS_ToFloat64(ctx, &d, v)) return JS_EXCEPTION;
    if (!(d - d == 0)) return JS_UNDEFINED;
    switch (magic) {
    case 0: if (d > 0) l->e.grosor = d; break;
    case 1: if (d >= 0 && d <= 1) { l->e.alfad = d; l->e.alfa = (LONG)(d * 255 + 0.5); } break;
    case 4: if (d > 0) l->e.inglete = d; break;
    case 5: l->e.raya0 = d; break;
    case 6: if (d >= 0) l->e.sdif = d; break;
    case 7: l->e.sox = d; break;
    case 8: l->e.soy = d; break;
    }
    return JS_UNDEFINED;
}
/* ctx.__filtro([cuentas]): las de ctx.filter (_lz_filtrar); sin ellas, ninguna */
static JSValue _lz_filtro_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LzFiltro *f = NULL;
    LONG n = 0, i;
    JSValue x;
    _LZ_ESTE;
    if (argc > 0 && JS_IsObject(argv[0])) {
        x = JS_GetPropertyStr(ctx, argv[0], "length");
        if (JS_ToInt32(ctx, &n, x)) return JS_EXCEPTION;
        JS_FreeValue(ctx, x);
        if (n > 4096) n = 4096;
    }
    if (n > 0) {
        f = (_LzFiltro *)calloc(1, sizeof(_LzFiltro) + n * sizeof(double));
        if (!f) return JS_UNDEFINED;
        f->refs = 1; f->n = n;
        for (i = 0; i < n; i++) {
            x = JS_GetPropertyUint32(ctx, argv[0], i);
            if (JS_ToFloat64(ctx, &f->v[i], x)) { JS_FreeValue(ctx, x); free(f); return JS_EXCEPTION; }
            JS_FreeValue(ctx, x);
        }
        for (i = 0; i < n; i += _lz_fpasos[(LONG)f->v[i]])
            if (!(f->v[i] >= 1 && f->v[i] <= 4) || i + _lz_fpasos[(LONG)f->v[i]] > n) { free(f); return JS_UNDEFINED; }
    }
    _lzf_soltar(l->e.filtro);
    l->e.filtro = f;
    return JS_UNDEFINED;
}
static JSValue _lz_setLineDash(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    double r[LZ_RAYAS];
    LONG n = 0, i;
    JSValue x;
    _LZ_ESTE;
    if (argc < 1 || !JS_IsObject(argv[0])) return JS_ThrowTypeError(ctx, "setLineDash: a sequence is required");
    x = JS_GetPropertyStr(ctx, argv[0], "length");
    if (JS_ToInt32(ctx, &i, x)) return JS_EXCEPTION;
    JS_FreeValue(ctx, x);
    if (i > LZ_RAYAS / 2) i = i > LZ_RAYAS || (i & 1) ? LZ_RAYAS / 2 : i;
    for (n = 0; n < i; n++) {
        x = JS_GetPropertyUint32(ctx, argv[0], n);
        if (JS_ToFloat64(ctx, &r[n], x)) { JS_FreeValue(ctx, x); return JS_EXCEPTION; }
        JS_FreeValue(ctx, x);
        if (!(r[n] >= 0 && r[n] - r[n] == 0)) return JS_UNDEFINED;
    }
    if (n & 1) { for (i = 0; i < n; i++) r[n + i] = r[i]; n *= 2; }
    memcpy(l->e.raya, r, n * sizeof(double));
    l->e.nraya = n;
    return JS_UNDEFINED;
}
static JSValue _lz_getLineDash(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; return _lz_lista(ctx, l->e.raya, (int)l->e.nraya);
}

/* === Degradados, patrones e imágenes === */

static JSValue _lzp_objeto(JSContext *ctx, _LzPintura *p) {
    JSValue o = JS_NewObjectClass(ctx, p->tipo == 4 ? _lzq_clase : _lzp_clase);
    if (JS_IsException(o)) { _lzp_soltar(p); return o; }
    p->obj = JS_VALUE_GET_PTR(o);
    JS_SetOpaque(o, p);
    return o;
}
static JSValue _lz_degradado(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int tipo) {
    double v[6];
    int n = tipo == 1 ? 4 : tipo == 2 ? 6 : 3, r;
    _LzPintura *p;
    _LZ_ESTE;
    r = _lz_numeros(ctx, argc, argv, n, v);
    if (r < 0) return JS_EXCEPTION;
    if (!r) return JS_ThrowTypeError(ctx, "The provided double value is non-finite.");
    if (tipo == 2 && (v[2] < 0 || v[5] < 0)) return _lz_error(ctx, "IndexSizeError", "The radius provided is less than 0.");
    p = (_LzPintura *)calloc(1, sizeof(_LzPintura));
    if (!p) return JS_ThrowOutOfMemory(ctx);
    p->refs = 1; p->tipo = tipo;
    if (tipo == 3) { p->c[0] = v[1]; p->c[1] = v[2]; p->c[2] = v[0]; } else memcpy(p->c, v, n * sizeof(double));
    return _lzp_objeto(ctx, p);
}
static JSValue _lzp_parada(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LzPintura *p = _lzp_de(this_val);
    double d;
    const char *t;
    ULONG c;
    LONG i;
    if (!p || p->tipo > 3) return JS_ThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return JS_ThrowTypeError(ctx, "2 arguments required, but only %d present.", argc);
    if (JS_ToFloat64(ctx, &d, argv[0])) return JS_EXCEPTION;
    if (!(d - d == 0)) return JS_ThrowTypeError(ctx, "The provided double value is non-finite.");
    if (d < 0 || d > 1) return _lz_error(ctx, "IndexSizeError", "The provided value is outside the range (0.0, 1.0).");
    t = JS_ToCString(ctx, argv[1]);
    if (!t) return JS_EXCEPTION;
    if (!_lz_sin_caso(t, "currentcolor")) c = 0xFF000000UL;
    else {
        c = _lz_leer_color(t, 0x01020304UL);
        if (c == 0x01020304UL && _lz_leer_color(t, 0x05060708UL) == 0x05060708UL) {
            JS_FreeCString(ctx, t);
            return _lz_error(ctx, "SyntaxError", "The value provided could not be parsed as a color.");
        }
    }
    JS_FreeCString(ctx, t);
    if (p->n >= p->cap) {
        LONG k = p->cap * 2 + 8;
        double *a = (double *)realloc(p->pos, k * sizeof(double));
        ULONG *b;
        if (!a) return JS_ThrowOutOfMemory(ctx);
        p->pos = a;
        b = (ULONG *)realloc(p->col, k * sizeof(ULONG));
        if (!b) return JS_ThrowOutOfMemory(ctx);
        p->col = b; p->cap = k;
    }
    for (i = p->n++; i > 0 && p->pos[i - 1] > d; i--) { p->pos[i] = p->pos[i - 1]; p->col[i] = p->col[i - 1]; }
    p->pos[i] = d; p->col[i] = c;
    return JS_UNDEFINED;
}
/* CanvasPattern.setTransform(matriz) */
static JSValue _lzp_matriz(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LzPintura *p = _lzp_de(this_val);
    double m[6];
    int r;
    if (!p || p->tipo != 4) return JS_ThrowTypeError(ctx, "Illegal invocation");
    r = _lz_de_matriz(ctx, argc ? argv[0] : JS_UNDEFINED, m);
    if (!r) return JS_EXCEPTION;
    if (r > 0) memcpy(p->m, m, sizeof(m));
    return JS_UNDEFINED;
}
/* __patron(imagen, x se repite, y se repite) */
static JSValue _lz_patron(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LzImagen *im = argc > 0 ? (_LzImagen *)JS_GetOpaque(argv[0], _lzi_clase) : NULL;
    _LzPintura *p;
    _LZ_ESTE;
    p = (_LzPintura *)calloc(1, sizeof(_LzPintura));
    if (!p) return JS_ThrowOutOfMemory(ctx);
    p->refs = 1; p->tipo = 4; p->im = im; p->m[0] = p->m[3] = 1;
    if (im) im->refs++;
    p->rx = argc > 1 && JS_ToBool(ctx, argv[1]); p->ry = argc > 2 && JS_ToBool(ctx, argv[2]);
    return _lzp_objeto(ctx, p);
}
static JSValue _lzi_objeto(JSContext *ctx, _LzImagen *im) {
    JSValue o;
    if (!im) return JS_NULL;
    o = JS_NewObjectClass(ctx, _lzi_clase);
    if (JS_IsException(o)) { _lzi_soltar(im); return o; }
    JS_SetOpaque(o, im);
    return o;
}
/* ctx.__imagen(): lo que tiene ahora el lienzo, para dibujarlo en otro (o en él) */
static JSValue _lz_imagen_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LZ_ESTE; return _lzi_objeto(ctx, _lz_imagen(l));
}
/* __dashweb_puntos(rgba, ancho, alto): la imagen de esos puntos */
static JSValue _lzi_de_puntos(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    double w = _LZ_A(1), h = _LZ_A(2);
    size_t off = 0, len = 0, por = 0, tam = 0;
    UBYTE *d;
    JSValue ab;
    _LzImagen *im;
    if (argc < 3 || !(w >= 1 && h >= 1 && w <= 32768 && h <= 32768)) return JS_NULL;
    ab = JS_GetTypedArrayBuffer(ctx, argv[0], &off, &len, &por);
    if (JS_IsException(ab)) return ab;
    d = JS_GetArrayBuffer(ctx, &tam, ab);
    JS_FreeValue(ctx, ab);
    if (!d || (double)len < floor(w) * floor(h) * 4 || off + len > tam) return JS_NULL;
    im = _lzi_nueva((LONG)w, (LONG)h);
    if (im) memcpy(im->p, d + off, (size_t)im->w * im->h * 4);
    return _lzi_objeto(ctx, im);
}
static JSValue _lzi_medida(JSContext *ctx, JSValueConst this_val, int magic) {
    _LzImagen *im = (_LzImagen *)JS_GetOpaque(this_val, _lzi_clase);
    return JS_NewInt32(ctx, im ? magic ? im->h : im->w : 0);
}
/* __dibuja(imagen, sx, sy, sw, sh, dx, dy, dw, dh) */
static JSValue _lz_dibuja_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _LzImagen *im = argc > 0 ? (_LzImagen *)JS_GetOpaque(argv[0], _lzi_clase) : NULL;
    double v[8];
    _LZ_ESTE;
    if (im && _lz_numeros(ctx, argc - 1, argv + 1, 8, v) > 0) _lz_dibujar(l, im, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
    return JS_UNDEFINED;
}
/* __letras(que, familia, peso, cursiva, tam, texto, x, y, lado, base, ancho maximo, entre letras, entre palabras): _lz_letras;
   da sus medidas */
static JSValue _lz_letras_js(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    double m[12], tam, x, y, maxw = 1e30;
    const char *f, *t;
    _LZ_ESTE;
    if (argc < 13) return JS_UNDEFINED;
    tam = _LZ_A(4); x = _LZ_A(6); y = _LZ_A(7);
    if (JS_IsNumber(argv[10])) maxw = _LZ_A(10);
    f = JS_ToCString(ctx, argv[1]);
    if (!f) return JS_EXCEPTION;
    t = JS_ToCString(ctx, argv[5]);
    if (!t) { JS_FreeCString(ctx, f); return JS_EXCEPTION; }
    memset(m, 0, sizeof(m));
    _lz_sin_kern = ((int)_LZ_A(0) & 4) != 0;
    _lz_versal = ((int)_LZ_A(0) >> 3) & 3;
    if (tam > 0) _lz_letras(l, (int)_LZ_A(0) & 3, f, (LONG)_LZ_A(2), (LONG)_LZ_A(3), tam, t, x, y, (int)_LZ_A(8), (int)_LZ_A(9), maxw, _LZ_A(11), _LZ_A(12), m);
    JS_FreeCString(ctx, f); JS_FreeCString(ctx, t);
    return ((int)_LZ_A(0) & 3) == 2 ? _lz_lista(ctx, m, 12) : JS_UNDEFINED;
}
/* __dashweb_imagen_de(img): los puntos de una imagen de la pagina que ya ha llegado; null si no */
static JSValue _lzi_de_nodo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _JsDom *d = _jsdom_de(ctx);
    _Dash_Nodo *n = argc > 0 ? _jsdom_nodo(ctx, argv[0]) : NULL;
    _LzImagen *im;
    if (!d || !d->doc || !n || !_lz_da_imagen || !_lz_da_imagen(d->doc, n)) return JS_NULL;
    im = _lz_dada;
    _lz_dada = NULL;
    return _lzi_objeto(ctx, im);
}
/* __dashweb_letra_pide(familia, peso, cursiva): 1, la pagina ya tiene esa letra; 2, esta por llegar (y se pide); 0, no es suya */
static JSValue _lz_letra_pide(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    _JsDom *d = _jsdom_de(ctx);
    const char *f;
    LONG r = 0;
    if (!d || !d->doc || !_lz_da_estado) return JS_NewInt32(ctx, 0);
    if (argc < 3) return JS_NewInt32(ctx, _lz_da_estado(d->doc, "", 0, 0));
    f = JS_ToCString(ctx, argv[0]);
    if (!f) return JS_EXCEPTION;
    r = _lz_da_estado(d->doc, f, (LONG)_LZ_A(1), (LONG)_LZ_A(2));
    JS_FreeCString(ctx, f);
    return JS_NewInt32(ctx, r);
}
