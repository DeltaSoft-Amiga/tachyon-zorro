/* Tachyon: el texto de un script, apretado cuando falta memoria (JS_PackSources).
 *
 * El texto se queda mientras viva alguna función suya: para compilar las perezosas y para toString(). En github.com son 7 MB,
 * y casi nada de eso se vuelve a leer. Apretado va en bloques de JZ_BLOQUE bytes, cada uno por su cuenta: para leer una
 * función se abren solo los suyos.
 *
 * El formato es el de los bloques de LZ4: un byte con cuántas letras sueltas (4 bits) y cuánto se copia de antes (4 bits, desde
 * 4), con más bytes si no caben; las letras; y a qué distancia está lo que se copia (2 bytes, primero el bajo). El último
 * trozo de un bloque no copia nada.
 *
 * x->t no se borra al soltar el texto: sigue siendo la dirección desde la que las funciones cuentan (debug.source), aunque
 * ya no se puede leer. Quien lo lee mira antes x->z.
 */
#define JZ_BLOQUE 32768
#define JZ_HASH_BITS 13
#define JZ_CADENA 12          /* cuántos sitios se prueban */
#define JZ_MINIMO 16384       /* los textos más cortos no se aprietan */

static inline uint32_t js_jz_hash(const uint8_t *p)
{
    uint32_t v = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    return (v * 2654435761U) >> (32 - JZ_HASH_BITS);
}

static int js_jz_largo(DynBuf *s, uint32_t n)
{
    while (n >= 255) {
        if (dbuf_putc(s, 255))
            return -1;
        n -= 255;
    }
    return dbuf_putc(s, n);
}

static int js_jz_trozo(DynBuf *s, const uint8_t *suelto, uint32_t n, uint32_t copia, uint32_t atras)
{
    uint32_t m = copia ? copia - 4 : 0;
    if (dbuf_putc(s, (n < 15 ? n : 15) << 4 | (m < 15 ? m : 15)))
        return -1;
    if (n >= 15 && js_jz_largo(s, n - 15))
        return -1;
    if (dbuf_put(s, suelto, n))
        return -1;
    if (!copia)
        return 0;
    if (dbuf_putc(s, atras & 255) || dbuf_putc(s, atras >> 8))
        return -1;
    return m >= 15 ? js_jz_largo(s, m - 15) : 0;
}

/* p[0:n], un bloque, detrás de s. cabeza: 1 << JZ_HASH_BITS; antes: JZ_BLOQUE */
static int js_jz_apretar(DynBuf *s, const uint8_t *p, uint32_t n, uint16_t *cabeza, uint16_t *antes)
{
    uint32_t i = 0, suelto = 0, h, c, k, l, mejor, donde, tope;
    memset(cabeza, 0, sizeof(*cabeza) << JZ_HASH_BITS);     /* (el sitio + 1; 0, ninguno) */
    while (i + 4 <= n) {
        h = js_jz_hash(p + i);
        mejor = 3;
        donde = 0;
        tope = n - i;
        for (c = cabeza[h], k = 0; c && k < JZ_CADENA; c = antes[c - 1], k++) {
            const uint8_t *q = p + c - 1;
            if (mejor >= tope)
                break;
            if (q[mejor] != p[i + mejor])
                continue;
            for (l = 0; l < tope && q[l] == p[i + l]; l++)
                continue;
            if (l > mejor) {
                mejor = l;
                donde = c - 1;
            }
        }
        antes[i] = cabeza[h];
        cabeza[h] = i + 1;
        if (mejor < 4) {
            i++;
            continue;
        }
        if (js_jz_trozo(s, p + suelto, i - suelto, mejor, i - donde))
            return -1;
        k = i + mejor;
        for (i++; i < k; i++) {
            if (i + 4 <= n) {
                h = js_jz_hash(p + i);
                antes[i] = cabeza[h];
                cabeza[h] = i + 1;
            }
        }
        suelto = k;
    }
    return js_jz_trozo(s, p + suelto, n - suelto, 0, 0);
}

/* los n primeros bytes de un bloque, a d; -1 si z no es de fiar */
static int js_jz_abrir(uint8_t *d, uint32_t n, const uint8_t *z, const uint8_t *fin)
{
    uint8_t *ini = d, *tope = d + n;
    const uint8_t *q;
    uint32_t k, m, b, atras;
    while (d < tope) {
        if (z >= fin)
            return -1;
        b = *z++;
        k = b >> 4;
        if (k == 15) {
            do {
                if (z >= fin)
                    return -1;
                k += *z;
            } while (*z++ == 255);
        }
        if (k > (uint32_t)(fin - z))
            return -1;
        if (k > (uint32_t)(tope - d))
            k = tope - d;
        memcpy(d, z, k);
        d += k;
        z += k;
        if (d >= tope)
            break;
        if (fin - z < 2)
            return -1;
        atras = z[0] | (uint32_t)z[1] << 8;
        z += 2;
        m = (b & 15) + 4;
        if (m == 19) {
            do {
                if (z >= fin)
                    return -1;
                m += *z;
            } while (*z++ == 255);
        }
        if (atras == 0 || atras > (uint32_t)(d - ini))
            return -1;
        if (m > (uint32_t)(tope - d))
            m = tope - d;
        for (q = d - atras; m; m--)
            *d++ = *q++;
    }
    return 0;
}

static JSTexto *js_texto_nuevo(JSContext *ctx, const char *p, size_t n)
{
    JSTexto *x = js_malloc(ctx, sizeof(*x));
    if (!x)
        return NULL;
    x->t = js_malloc(ctx, n + 1);
    if (!x->t) {
        js_free(ctx, x);
        return NULL;
    }
    x->ref_count = 1;
    x->len = n;
    x->hechas = 0;
    x->z = NULL;
    x->sitios = NULL;
    memcpy(x->t, p, n);
    x->t[n] = '\0';
    list_add_tail(&x->link, &ctx->rt->textos);
    return x;
}

static JSTexto *js_texto_dup(JSTexto *x)
{
    if (x)
        x->ref_count++;
    return x;
}

static void js_texto_soltar(JSRuntime *rt, JSTexto *x)
{
    if (x && --x->ref_count == 0) {
        list_del(&x->link);
        if (x->z) {
            js_free_rt(rt, x->z);
            js_free_rt(rt, x->sitios);
        } else {
            js_free_rt(rt, x->t);
        }
        js_free_rt(rt, x);
    }
}

/* Una copia de lo que hay en x desde 'de' (una dirección suya, como debug.source), con un 0 detrás; NULL, con su excepción,
   si no cabe */
static char *js_texto_copia(JSContext *ctx, JSTexto *x, const char *de, uint32_t n)
{
    uint32_t pos = de - x->t, k = pos / JZ_BLOQUE, desde = pos % JZ_BLOQUE, hecho = 0, m;
    uint8_t *r = js_malloc(ctx, n + 1), *bloque;
    if (!r)
        return NULL;
    if (!x->z) {
        memcpy(r, de, n);
        hecho = n;
    }
    if (desde && hecho < n) {
        m = JZ_BLOQUE - desde;
        if (m > n)
            m = n;
        bloque = js_malloc(ctx, desde + m);
        if (!bloque || js_jz_abrir(bloque, desde + m, x->z + x->sitios[k], x->z + x->sitios[k + 1])) {
            js_free(ctx, bloque);
            goto mal;
        }
        memcpy(r, bloque + desde, m);
        js_free(ctx, bloque);
        hecho = m;
        k++;
    }
    for (; hecho < n; hecho += m, k++) {
        m = n - hecho < JZ_BLOQUE ? n - hecho : JZ_BLOQUE;
        if (js_jz_abrir(r + hecho, m, x->z + x->sitios[k], x->z + x->sitios[k + 1]))
            goto mal;
    }
    r[n] = '\0';
    return (char *)r;
 mal:
    js_free(ctx, r);
    if (!JS_HasException(ctx))
        JS_ThrowInternalError(ctx, "packed source");
    return NULL;
}

/* 0 si ahora ocupa menos; -1 si no cabe o no compensa */
static int js_texto_apretar(JSRuntime *rt, JSTexto *x)
{
    uint32_t n = (x->len + JZ_BLOQUE - 1) / JZ_BLOQUE, i, m;
    uint16_t *cabeza = js_malloc_rt(rt, sizeof(*cabeza) << JZ_HASH_BITS), *antes = js_malloc_rt(rt, sizeof(*antes) * JZ_BLOQUE);
    uint32_t *sitios = js_malloc_rt(rt, (n + 1) * sizeof(*sitios));
    uint8_t *z;
    DynBuf s;
    int r = -1;
    dbuf_init2(&s, rt, (DynBufReallocFunc *)js_realloc_rt);
    if (!cabeza || !antes || !sitios)
        goto fin;
    /* (de una vez lo que suele hacer falta: crecer poco a poco parte la memoria) */
    if (dbuf_claim(&s, x->len / 2))
        goto fin;
    for (i = 0; i < n; i++) {
        sitios[i] = s.size;
        m = x->len - i * JZ_BLOQUE;
        if (js_jz_apretar(&s, (uint8_t *)x->t + i * JZ_BLOQUE, m < JZ_BLOQUE ? m : JZ_BLOQUE, cabeza, antes)
            || s.size > x->len / 4 * 3)
            goto fin;
    }
    sitios[n] = s.size;
    z = js_realloc_rt(rt, s.buf, s.size);
    x->z = z ? z : s.buf;
    x->sitios = sitios;
    s.buf = NULL;
    sitios = NULL;
    js_free_rt(rt, x->t);
    r = 0;
 fin:
    js_free_rt(rt, s.buf);
    js_free_rt(rt, sitios);
    js_free_rt(rt, antes);
    js_free_rt(rt, cabeza);
    return r;
}

/* Aprieta textos, el más largo primero, hasta soltar 'goal' bytes: los que ha soltado. No se puede llamar mientras se compila */
size_t JS_PackSources(JSRuntime *rt, size_t goal)
{
    size_t antes = rt->malloc_ctx.malloc_state.malloc_size, ahora;
    struct list_head *el;
    JSTexto *x, *m;
    uint32_t tope = UINT32_MAX;
    for (;;) {
        ahora = rt->malloc_ctx.malloc_state.malloc_size;
        if (ahora < antes && antes - ahora >= goal)
            break;
        /* (el que no se deja no se vuelve a probar en esta llamada) */
        m = NULL;
        list_for_each(el, &rt->textos) {
            x = list_entry(el, JSTexto, link);
            if (!x->z && x->len >= JZ_MINIMO && x->len < tope && (!m || x->len > m->len))
                m = x;
        }
        if (!m)
            break;
        if (js_texto_apretar(rt, m))
            tope = m->len;
    }
    return ahora < antes ? antes - ahora : 0;
}
