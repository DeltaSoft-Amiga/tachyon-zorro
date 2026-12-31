/* CompressionStream y DecompressionStream (Compression Standard): __dashweb_zip, que usa el preludio (lib/jsdom_preludio.js).
   deflate, deflate-raw y gzip con la zlib de Dash (runtime/zlib: sus nombres empiezan por z_ y va sin gzip, asi que la cabecera y la
   cola del gzip se hacen aqui); brotli, solo descomprimir, con el de third_party/brotli. En su propio objeto: solo entra en los
   programas que traen lib/jsdom.dash, que son los que enlazan la zlib entera. */
#include <exec/types.h>
#include <string.h>
#include "quickjs.h"
#define Z_PREFIX
#include "zlib.h"
#include <brotli/decode.h>

JSContext *js_contexto(LONG js);    /* src_c/tachyon.c */

#define ZIP_TROZO 65536
enum { ZIP_ZLIB, ZIP_CRUDO, ZIP_GZIP, ZIP_BROTLI };
/* por donde va un gzip que se lee */
enum { GZ_FIJA, GZ_EXTRA_LARGO, GZ_EXTRA, GZ_NOMBRE, GZ_NOTA, GZ_CRC16, GZ_DATOS, GZ_COLA };

typedef struct {
    JSRuntime *rt;
    int formato, abre;
    int vivo;                   /* hay algo de zlib o de Brotli por soltar */
    int acabado;                /* leido hasta su final */
    z_stream z;
    BrotliDecoderState *br;
    uLong crc, tam;             /* gzip: de lo que hay sin comprimir */
    int fase, van;
    unsigned falta;
    uint8_t cab[10];
} _Zip;

typedef struct _ZipTrozo { struct _ZipTrozo *sig; uint8_t *p; size_t n; } _ZipTrozo;
typedef struct { _ZipTrozo *pri, *ult; } _ZipLista;

static JSClassID _zip_clase;

static voidpf _zip_pide(voidpf rt, uInt n, uInt tam) { return js_malloc_rt((JSRuntime *)rt, (size_t)n * tam); }
static void _zip_da(voidpf rt, voidpf p) { js_free_rt((JSRuntime *)rt, p); }
static void *_zip_br_pide(void *rt, size_t n) { return js_malloc_rt((JSRuntime *)rt, n); }
static void _zip_br_da(void *rt, void *p) { if (p) js_free_rt((JSRuntime *)rt, p); }

static void _zip_suelta(_Zip *q) {
    if (!q->vivo) return;
    q->vivo = 0;
    if (q->formato == ZIP_BROTLI) BrotliDecoderDestroyInstance(q->br);
    else if (q->abre) inflateEnd(&q->z);
    else deflateEnd(&q->z);
}

static void _zip_finalizar(JSRuntime *rt, JSValue v) {
    _Zip *q = (_Zip *)JS_GetOpaque(v, _zip_clase);
    if (!q) return;
    _zip_suelta(q);
    js_free_rt(rt, q);
}

static void _zip_vacia(JSRuntime *rt, _ZipLista *l) {
    _ZipTrozo *t = l->pri, *s;
    for (; t; t = s) { s = t->sig; js_free_rt(rt, t->p); js_free_rt(rt, t); }
    l->pri = l->ult = NULL;
}

/* sitio para escribir: el del ultimo trozo o uno nuevo; 0 si no hay memoria */
static uint8_t *_zip_sitio(JSRuntime *rt, _ZipLista *l, size_t *hay) {
    _ZipTrozo *t = l->ult;
    if (!t || t->n == ZIP_TROZO) {
        t = (_ZipTrozo *)js_malloc_rt(rt, sizeof(*t));
        if (!t) return NULL;
        t->p = (uint8_t *)js_malloc_rt(rt, ZIP_TROZO);
        if (!t->p) { js_free_rt(rt, t); return NULL; }
        t->n = 0;
        t->sig = NULL;
        if (l->ult) l->ult->sig = t; else l->pri = t;
        l->ult = t;
    }
    *hay = ZIP_TROZO - t->n;
    return t->p + t->n;
}

static int _zip_pon(JSRuntime *rt, _ZipLista *l, const uint8_t *b, size_t n) {
    size_t hay, k;
    uint8_t *d;
    while (n) {
        d = _zip_sitio(rt, l, &hay);
        if (!d) return -3;
        k = n < hay ? n : hay;
        memcpy(d, b, k);
        l->ult->n += k;
        b += k;
        n -= k;
    }
    return 0;
}

/* Las que siguen: 0 bien, -1 los datos no valen, -3 no hay memoria */
static int _zip_comprime(_Zip *q, const uint8_t *b, size_t n, int fin, _ZipLista *l) {
    size_t hay;
    uint8_t *d;
    int r;
    if (q->formato == ZIP_GZIP) {
        if (!q->fase) {
            /* sin nombre ni fecha y con el "Unix" de los demas navegadores */
            static const uint8_t cab[10] = { 0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3 };
            q->fase = 1;
            if (_zip_pon(q->rt, l, cab, 10)) return -3;
        }
        if (n) q->crc = crc32(q->crc, b, (uInt)n);
        q->tam += n;
    }
    q->z.next_in = (Bytef *)b;
    q->z.avail_in = (uInt)n;
    do {
        d = _zip_sitio(q->rt, l, &hay);
        if (!d) return -3;
        q->z.next_out = d;
        q->z.avail_out = (uInt)hay;
        r = deflate(&q->z, fin ? Z_FINISH : Z_NO_FLUSH);
        l->ult->n += hay - q->z.avail_out;
        if (r == Z_STREAM_ERROR) return -1;
    } while (r != Z_STREAM_END && (fin || q->z.avail_in || !q->z.avail_out));
    if (fin && q->formato == ZIP_GZIP) {
        uint8_t cola[8];
        int i;
        for (i = 0; i < 4; i++) { cola[i] = (uint8_t)(q->crc >> (8 * i)); cola[4 + i] = (uint8_t)(q->tam >> (8 * i)); }
        if (_zip_pon(q->rt, l, cola, 8)) return -3;
    }
    return 0;
}

/* La cabecera de un gzip (RFC 1952), byte a byte: puede llegar en trozos. crc, el de la cabecera hasta los datos */
static int _zip_cabecera(_Zip *q, const uint8_t **b, size_t *n) {
    while (*n && q->fase < GZ_DATOS) {
        uint8_t c = *(*b)++;
        int pasa = 0;
        (*n)--;
        if (q->fase == GZ_CRC16) {
            if (c != (uint8_t)(q->crc >> (8 * q->van))) return -1;
            pasa = ++q->van == 2;
        } else {
            q->crc = crc32(q->crc, &c, 1);
            if (q->fase == GZ_FIJA) {
                q->cab[q->van++] = c;
                if ((q->van == 1 && c != 0x1f) || (q->van == 2 && c != 0x8b) || (q->van == 3 && c != 8) || (q->van == 4 && (c & 0xe0))) return -1;
                pasa = q->van == 10;
            } else if (q->fase == GZ_EXTRA_LARGO) {
                q->falta |= (unsigned)c << (8 * q->van);
                pasa = ++q->van == 2;
            } else if (q->fase == GZ_EXTRA) pasa = --q->falta == 0;
            else pasa = c == 0;
        }
        /* (a la siguiente de las que dice FLG) */
        while (pasa) {
            q->fase++;
            q->van = 0;
            if (q->fase == GZ_EXTRA_LARGO) pasa = !(q->cab[3] & 4);
            else if (q->fase == GZ_EXTRA) pasa = !q->falta;
            else if (q->fase == GZ_NOMBRE) pasa = !(q->cab[3] & 8);
            else if (q->fase == GZ_NOTA) pasa = !(q->cab[3] & 16);
            else if (q->fase == GZ_CRC16) pasa = !(q->cab[3] & 2);
            else { q->crc = crc32(0, NULL, 0); pasa = 0; }
        }
    }
    return 0;
}

/* *n, lo que queda de b sin leer: lo que hay tras el final */
static int _zip_abre(_Zip *q, const uint8_t *b, size_t *n, _ZipLista *l) {
    size_t hay, k;
    uint8_t *d;
    int r;
    if (q->formato == ZIP_BROTLI) {
        BrotliDecoderResult s;
        do {
            d = _zip_sitio(q->rt, l, &hay);
            if (!d) return -3;
            k = hay;
            s = BrotliDecoderDecompressStream(q->br, n, &b, &hay, &d, NULL);
            l->ult->n += k - hay;
            if (s == BROTLI_DECODER_RESULT_ERROR)
                return BrotliDecoderGetErrorCode(q->br) <= BROTLI_DECODER_ERROR_ALLOC_CONTEXT_MODES ? -3 : -1;
        } while (s == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT);
        q->acabado = s == BROTLI_DECODER_RESULT_SUCCESS;
        return 0;
    }
    if (q->formato == ZIP_GZIP && q->fase < GZ_DATOS && _zip_cabecera(q, &b, n)) return -1;
    if (q->formato != ZIP_GZIP || q->fase == GZ_DATOS) {
        q->z.next_in = (Bytef *)b;
        q->z.avail_in = (uInt)*n;
        do {
            d = _zip_sitio(q->rt, l, &hay);
            if (!d) return -3;
            q->z.next_out = d;
            q->z.avail_out = (uInt)hay;
            r = inflate(&q->z, Z_NO_FLUSH);
            k = hay - q->z.avail_out;
            l->ult->n += k;
            if (q->formato == ZIP_GZIP) { q->crc = crc32(q->crc, d, (uInt)k); q->tam += k; }
            if (r == Z_MEM_ERROR) return -3;
            /* (Z_BUF_ERROR: no habia nada que hacer) */
            if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) return -1;
        } while (r == Z_OK && (q->z.avail_in || !q->z.avail_out));
        b = q->z.next_in;
        *n = q->z.avail_in;
        if (r == Z_STREAM_END) {
            if (q->formato == ZIP_GZIP) { q->fase = GZ_COLA; q->van = 0; }
            else q->acabado = 1;
        }
    }
    if (q->formato == ZIP_GZIP && q->fase == GZ_COLA)
        while (*n && !q->acabado) {
            uLong v = q->van < 4 ? q->crc : q->tam;
            if (*b++ != (uint8_t)(v >> (8 * (q->van & 3)))) return -1;
            (*n)--;
            q->acabado = ++q->van == 8;
        }
    return 0;
}

static void _zip_libera_trozo(JSRuntime *rt, void *o, void *p) { js_free_rt(rt, p); }

/* los trozos, en un array de Uint8Array */
static JSValue _zip_salida(JSContext *ctx, _ZipLista *l) {
    JSRuntime *rt = JS_GetRuntime(ctx);
    JSValue r = JS_NewArray(ctx), ab, u;
    JSValueConst a[3];
    _ZipTrozo *t;
    uint8_t *p;
    uint32_t i = 0;
    while (!JS_IsException(r) && (t = l->pri)) {
        l->pri = t->sig;
        if (!t->n) { js_free_rt(rt, t->p); js_free_rt(rt, t); continue; }
        p = t->n < ZIP_TROZO ? (uint8_t *)js_realloc_rt(rt, t->p, t->n) : t->p;
        if (!p) p = t->p;
        ab = JS_NewArrayBuffer(ctx, p, t->n, _zip_libera_trozo, NULL, 0);
        js_free_rt(rt, t);
        if (JS_IsException(ab)) js_free_rt(rt, p);
        /* (mira los tres argumentos aunque se le diga que hay uno) */
        a[0] = ab;
        a[1] = a[2] = JS_UNDEFINED;
        u = JS_IsException(ab) ? JS_EXCEPTION : JS_NewTypedArray(ctx, 1, a, JS_TYPED_ARRAY_UINT8);
        JS_FreeValue(ctx, ab);
        if (JS_IsException(u) || JS_SetPropertyUint32(ctx, r, i++, u) < 0) { JS_FreeValue(ctx, r); r = JS_EXCEPTION; }
    }
    if (!l->pri) l->ult = NULL;
    _zip_vacia(rt, l);
    return r;
}

/* __dashweb_zip(formato, abre): uno nuevo. __dashweb_zip(el, Uint8Array o null, fin): lo que sale, en un array de Uint8Array; con
   .sobra si habia algo tras el final. TypeError si lo que llega no vale */
static JSValue _zip_js(JSContext *ctx, JSValueConst este, int argc, JSValueConst *argv) {
    JSRuntime *rt = JS_GetRuntime(ctx);
    _Zip *q;
    _ZipLista l = { NULL, NULL };
    size_t off = 0, n = 0, por = 0, tam = 0;
    uint8_t *b = NULL;
    JSValue v;
    int r, fin;
    if (argc < 2) return JS_UNDEFINED;
    if (JS_IsNumber(argv[0])) {
        int32_t f = 0;
        JS_ToInt32(ctx, &f, argv[0]);
        q = (_Zip *)js_malloc_rt(rt, sizeof(_Zip));
        if (!q) return JS_ThrowOutOfMemory(ctx);
        memset(q, 0, sizeof(*q));
        q->rt = rt;
        q->formato = f;
        q->abre = JS_ToBool(ctx, argv[1]);
        q->z.zalloc = _zip_pide;
        q->z.zfree = _zip_da;
        q->z.opaque = rt;
        q->crc = crc32(0, NULL, 0);
        if (f == ZIP_BROTLI) r = (q->br = BrotliDecoderCreateInstance(_zip_br_pide, _zip_br_da, rt)) ? Z_OK : Z_MEM_ERROR;
        else if (q->abre) r = inflateInit2(&q->z, f == ZIP_ZLIB ? MAX_WBITS : -MAX_WBITS);
        else r = deflateInit2(&q->z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, f == ZIP_ZLIB ? MAX_WBITS : -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
        if (r != Z_OK) { js_free_rt(rt, q); return JS_ThrowOutOfMemory(ctx); }
        q->vivo = 1;
        v = JS_NewObjectClass(ctx, _zip_clase);
        if (JS_IsException(v)) { _zip_suelta(q); js_free_rt(rt, q); return v; }
        JS_SetOpaque(v, q);
        return v;
    }
    q = (_Zip *)JS_GetOpaque(argv[0], _zip_clase);
    if (!q) return JS_ThrowTypeError(ctx, "Illegal invocation");
    fin = argc > 2 && JS_ToBool(ctx, argv[2]);
    v = JS_UNDEFINED;
    if (!JS_IsNull(argv[1])) {
        v = JS_GetTypedArrayBuffer(ctx, argv[1], &off, &n, &por);
        if (JS_IsException(v)) return v;
        b = JS_GetArrayBuffer(ctx, &tam, v);
        if (!b || off + n > tam) { n = 0; JS_FreeValue(ctx, JS_GetException(ctx)); }
        else b += off;
    }
    if (!q->abre) r = q->vivo ? _zip_comprime(q, b, n, fin, &l) : -1;
    else r = q->vivo && !q->acabado && n ? _zip_abre(q, b, &n, &l) : 0;
    JS_FreeValue(ctx, v);
    if (r == 0 && q->abre && fin && !q->acabado) r = -2;
    if (r || fin || q->acabado) _zip_suelta(q);
    if (r) {
        _zip_vacia(rt, &l);
        if (r == -3) return JS_ThrowOutOfMemory(ctx);
        return JS_ThrowTypeError(ctx, r == -2 ? "Compressed input was truncated." : "The compressed data was not valid.");
    }
    v = _zip_salida(ctx, &l);
    if (q->abre && q->acabado && n && !JS_IsException(v)) JS_SetPropertyStr(ctx, v, "sobra", JS_TRUE);
    return v;
}

/* (lib/jsdom.dash, antes del preludio) */
void jsdom_compresion(LONG js) {
    JSContext *ctx = js_contexto(js);
    JSValue global;
    static const JSClassDef clase = { "__Zip", _zip_finalizar };
    if (!ctx) return;
    JS_NewClassID(&_zip_clase);
    if (!JS_IsRegisteredClass(JS_GetRuntime(ctx), _zip_clase)) JS_NewClass(JS_GetRuntime(ctx), _zip_clase, &clase);
    global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "__dashweb_zip", JS_NewCFunction(ctx, _zip_js, "__dashweb_zip", 3));
    JS_FreeValue(ctx, global);
}
