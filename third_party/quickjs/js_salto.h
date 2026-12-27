/* Tachyon: hasta dónde llega un paréntesis, un corchete o una llave, sin analizar lo de dentro.
 *
 * js_parse_skip_parens_token() mira qué hay detrás de un "(...)" para saber si es una función flecha (o de un "[...]" o
 * "{...}", si es un destructuring) leyendo todo lo de dentro con next_token(): crea cada nombre, cada texto y cada
 * número, y lo hace otra vez en cada nivel. Un script empaquetado es "(()=>{ ... })()", con "(" dentro de "(": en el de
 * la portada de GitHub (2,3 MB) era el 29 % de compilarlo.
 *
 * js_pz_buscar() solo empareja: salta textos, comentarios, plantillas y expresiones regulares sin crear nada, y se queda
 * con lo que ocupa cada tramo grande, así que los de dentro ya no se miran. Si duda, lo dice y se hace como siempre.
 */

/* lo que se sabe de un tramo */
#define PZ_PUNTOYCOMA   1   /* un ";" suelto directamente dentro (SKIP_HAS_SEMI) */
#define PZ_PUNTOS       2   /* un "..." directamente dentro (SKIP_HAS_ELLIPSIS) */
#define PZ_IGUAL        4   /* un "=" a cualquier nivel (SKIP_HAS_ASSIGNMENT) */
#define PZ_ENTERA       8   /* lo de dentro no se puede dejar para luego: eval( o algo dudoso */
#define PZ_SUPER       16   /* dice super */
#define PZ_NEW_TARGET  32   /* dice new.algo */
#define PZ_PRIVADO     64   /* dice #nombre */
#define PZ_BITS         7
#define PZ_DE_FUERA (PZ_IGUAL | PZ_ENTERA | PZ_SUPER | PZ_NEW_TARGET | PZ_PRIVADO)  /* valen también para el de fuera */
#define PZ_MINIMO      96   /* de aquí para abajo no se apunta: mirarlo otra vez cuesta menos */
#define PZ_HONDO     1000

typedef struct JSPzTramo {
    uint32_t ini;    /* desde buf_start */
    uint32_t largo;  /* hasta detrás del cierre, << PZ_BITS, y lo que se sabe */
} JSPzTramo;

typedef struct JSPzAbierto {
    int tramo;       /* en pz_tramos, o -1 */
    uint8_t cierra;  /* ')', ']', '}' o '`' (la llave de un ${ de plantilla) */
    uint8_t bits;
    uint8_t cabeza;  /* el "(" de un if, while, for o with: detrás de su ")" puede ir una expresión regular */
} JSPzAbierto;

enum { PZ_C_RARO, PZ_C_ESPACIO, PZ_C_NOMBRE, PZ_C_CIFRA, PZ_C_TEXTO, PZ_C_PLANTILLA, PZ_C_ABRE, PZ_C_CIERRA, PZ_C_BARRA,
       PZ_C_PUNTO, PZ_C_IGUAL, PZ_C_OPERADOR, PZ_C_SIGNO, PZ_C_COMA, PZ_C_ESCAPE, PZ_C_ALTO, PZ_C_ALMOHADILLA };

static uint8_t pz_clase[256];

static void js_pz_clases(void)
{
    int i;
    const char *p;
    for (i = 128; i < 256; i++) pz_clase[i] = PZ_C_ALTO;
    for (i = '0'; i <= '9'; i++) pz_clase[i] = PZ_C_CIFRA;
    for (i = 'a'; i <= 'z'; i++) pz_clase[i] = pz_clase[i - 32] = PZ_C_NOMBRE;
    pz_clase['_'] = pz_clase['$'] = PZ_C_NOMBRE;
    for (p = " \t\n\r\f\v"; *p; p++) pz_clase[(uint8_t)*p] = PZ_C_ESPACIO;
    pz_clase['"'] = pz_clase['\''] = PZ_C_TEXTO;
    pz_clase['`'] = PZ_C_PLANTILLA;
    pz_clase['('] = pz_clase['['] = pz_clase['{'] = PZ_C_ABRE;
    pz_clase[')'] = pz_clase[']'] = pz_clase['}'] = PZ_C_CIERRA;
    pz_clase['/'] = PZ_C_BARRA;
    pz_clase['.'] = PZ_C_PUNTO;
    pz_clase['='] = PZ_C_IGUAL;
    for (p = "*%&|^<>!?"; *p; p++) pz_clase[(uint8_t)*p] = PZ_C_OPERADOR;
    pz_clase['+'] = pz_clase['-'] = PZ_C_SIGNO;
    for (p = ",;:~"; *p; p++) pz_clase[(uint8_t)*p] = PZ_C_COMA;
    pz_clase['\\'] = PZ_C_ESCAPE;
    pz_clase['#'] = PZ_C_ALMOHADILLA;
}

/* ¿Detrás de esta palabra una "/" empieza una expresión regular? Las reservadas, menos las que son un valor: lo mismo que
   is_regexp_allowed(), que también da por buenas of y yield. -1: según dónde (await) */
static int js_pz_palabra(const uint8_t *p, size_t n)
{
    static const char *const t[] = {
        "if", "else", "return", "var", "delete", "void", "typeof", "new", "in", "instanceof", "do", "while", "for",
        "break", "continue", "switch", "case", "default", "throw", "try", "catch", "finally", "function", "debugger",
        "with", "class", "const", "enum", "export", "extends", "import", "of", "yield", NULL};
    int i;
    if (n < 2 || n > 10)
        return 0;
    for (i = 0; t[i]; i++)
        if (t[i][0] == p[0] && strlen(t[i]) == n && !memcmp(t[i], p, n))
            return 1;
    return n == 5 && !memcmp(p, "await", 5) ? -1 : 0;
}

/* detrás de la expresión regular que empieza en p ("/"), con sus letras; NULL si no acaba en su línea */
static const uint8_t *js_pz_regexp(const uint8_t *p, const uint8_t *fin)
{
    BOOL clase = FALSE;
    for (p++;; p++) {
        if (p >= fin || *p == '\n' || *p == '\r')
            return NULL;
        if (*p == '\\') {
            p++;
            if (p >= fin || *p == '\n' || *p == '\r')
                return NULL;
        } else if (*p == '[') {
            clase = TRUE;
        } else if (*p == ']') {
            clase = FALSE;
        } else if (*p == '/' && !clase) {
            break;
        }
    }
    for (p++; pz_clase[*p] == PZ_C_NOMBRE || pz_clase[*p] == PZ_C_CIFRA; p++)
        continue;
    return p;
}

static int js_pz_nombre_poner(JSRuntime *rt, JSPzNombres *c, const uint8_t *p, uint32_t n, uint32_t h);

/* Empareja lo que se abre en p con su cierre: detrás de él, y *pbits; NULL si no se sabe (algo sin cerrar, o que aquí no
   se entiende). apuntar: los tramos grandes, a pz_tramos. nombres: los nombres que no son propiedades (p puede ser
   entonces cualquier sitio y hasta es donde acaba; sin emparejar nada fuera) */
static inline __attribute__((always_inline)) const uint8_t *
js_pz_mirar(JSParseState *s, const uint8_t *p, const uint8_t *hasta, int *pbits, const BOOL apuntar,
            JSPzNombres *const nombres)
{
    JSContext *ctx = s->ctx;
    const uint8_t *fin = s->buf_end, *pal = NULL, *q;
    JSPzAbierto *pila = s->pz_pila, *a;
    size_t npal = 0;
    int nivel = 0, c, primero = s->pz_n;
    /* lo último: 0, algo detrás de lo que puede ir una expresión regular; 1, un valor; 2, una palabra (pal); 3, un "}" */
    int ultimo = 0;
    BOOL propiedad = FALSE;   /* detrás de un punto */
    uint32_t h;

    if (nombres) {
        pila[0].tramo = -1; pila[0].cierra = 0; pila[0].bits = 0; pila[0].cabeza = 0;
        nivel = 1;
    }
    for (;;) {
        c = *p;
        if (nombres && p >= hasta)
            return p;
        switch (pz_clase[c]) {
        case PZ_C_ESPACIO:
            p++;
            continue;
        case PZ_C_NOMBRE:
        nombre:
            pal = p;
            if (nombres) {
                h = 0;
                do {
                    h = (h << 5) - h + *p++;
                } while (pz_clase[*p] == PZ_C_NOMBRE || pz_clase[*p] == PZ_C_CIFRA);
            } else {
                do {
                    p++;
                } while (pz_clase[*p] == PZ_C_NOMBRE || pz_clase[*p] == PZ_C_CIFRA);
            }
            npal = p - pal;
            if (unlikely(pz_clase[*p] == PZ_C_ESCAPE || pz_clase[*p] == PZ_C_ALTO)) {
                /* (un nombre con letras de fuera de ASCII o con \u: entero aquí, y no se deja para luego) */
                c = pz_clase[*p] == PZ_C_ALTO ? unicode_from_utf8(p, UTF8_CHAR_LEN_MAX, &q) : 0;
                if (c == 0 || c == -1 || lre_js_is_ident_next(c)) {
                    if (c == 0 || c == -1)
                        goto mal;
                    pila[nivel - 1].bits |= PZ_ENTERA;
                    p = q;
                    for (;;) {
                        if (pz_clase[*p] == PZ_C_NOMBRE || pz_clase[*p] == PZ_C_CIFRA) { p++; continue; }
                        if (pz_clase[*p] == PZ_C_ESCAPE)
                            goto mal;
                        if (pz_clase[*p] != PZ_C_ALTO)
                            break;
                        c = unicode_from_utf8(p, UTF8_CHAR_LEN_MAX, &q);
                        if (c == -1)
                            goto mal;
                        if (!lre_js_is_ident_next(c))
                            break;
                        p = q;
                    }
                    ultimo = 1;
                    propiedad = FALSE;
                    continue;
                }
            }
            if (propiedad) {
                propiedad = FALSE;
                ultimo = 1;
                continue;
            }
            ultimo = 2;
            if (nombres) {
                if (js_pz_nombre_poner(ctx->rt, nombres, pal, npal, h))
                    goto mal;
            } else if (npal == 4 && pal[0] == 'e' && pal[1] == 'v' && pal[2] == 'a' && pal[3] == 'l') {
                /* (un eval directo puede nombrar cualquier variable de fuera; "(0,eval)(...)" no) */
                for (q = p; pz_clase[*q] == PZ_C_ESPACIO; q++)
                    continue;
                if (*q == '(' || *q == '?' || *q == '/')
                    pila[nivel - 1].bits |= PZ_ENTERA;
                if (*q == ')') {
                    /* "(eval)(...)" también es directo */
                    for (q = pal; q > s->buf_start && pz_clase[q[-1]] == PZ_C_ESPACIO; q--)
                        continue;
                    if (q > s->buf_start && (q[-1] == '(' || q[-1] == '/'))
                        pila[nivel - 1].bits |= PZ_ENTERA;
                }
            } else if (npal == 5 && pal[0] == 's' && !memcmp(pal, "super", 5)) {
                pila[nivel - 1].bits |= PZ_SUPER;
            } else if (npal == 3 && pal[0] == 'n' && pal[1] == 'e' && pal[2] == 'w') {
                for (q = p; pz_clase[*q] == PZ_C_ESPACIO; q++)
                    continue;
                if (*q == '.' || *q == '/')
                    pila[nivel - 1].bits |= PZ_NEW_TARGET;
            }
            continue;
        case PZ_C_CIFRA:
        cifra:
            /* (con un punto, su exponente y sus letras; "1e+5" queda partido y da igual) */
            q = *p == '.' ? NULL : p;
            do {
                p++;
                if (*p == '.' && q) {
                    q = NULL;
                    p++;
                }
            } while (pz_clase[*p] == PZ_C_CIFRA || pz_clase[*p] == PZ_C_NOMBRE);
            ultimo = 1;
            propiedad = FALSE;
            continue;
        case PZ_C_TEXTO:
            for (p++; *p != c; p++) {
                if (*p == '\\') {
                    p++;
                    if (*p == '\r' && p[1] == '\n')
                        p++;
                    if (*p == 0 && p >= fin)
                        goto mal;
                } else if (*p == '\n' || *p == '\r' || (*p == 0 && p >= fin)) {
                    goto mal;
                }
            }
            p++;
            ultimo = 1;
            continue;
        case PZ_C_PLANTILLA:
            p++;
        plantilla:
            for (;; p++) {
                if (*p == '`') {
                    p++;
                    ultimo = 1;
                    break;
                }
                if (*p == '\\') {
                    p++;
                } else if (*p == '$' && p[1] == '{') {
                    p++;
                    c = '`';
                    goto abre;
                }
                if (*p == 0 && p >= fin)
                    goto mal;
            }
            continue;
        case PZ_C_ABRE:
            c = c == '(' ? ')' : c + 2;
        abre:
            if (nivel >= PZ_HONDO)
                goto mal;
            a = &pila[nivel++];
            a->cierra = c;
            a->bits = 0;
            a->tramo = -1;
            a->cabeza = c == ')' && ultimo == 2 && npal >= 2 && npal <= 5
                && ((npal == 2 && pal[0] == 'i' && pal[1] == 'f') || (npal == 3 && !memcmp(pal, "for", 3))
                    || (npal == 5 && !memcmp(pal, "while", 5)) || (npal == 4 && !memcmp(pal, "with", 4)));
            if (apuntar) {
                if (s->pz_n >= s->pz_cabe) {
                    int cabe = s->pz_cabe ? s->pz_cabe * 2 : 256;
                    JSPzTramo *t = js_realloc_rt(ctx->rt, s->pz_tramos, cabe * sizeof(*t));
                    if (!t)
                        goto mal;
                    s->pz_tramos = t;
                    s->pz_cabe = cabe;
                }
                a->tramo = s->pz_n;
                s->pz_tramos[s->pz_n].ini = p - s->buf_start;
                s->pz_tramos[s->pz_n].largo = 0;
                s->pz_n++;
            }
            p++;
            ultimo = 0;
            continue;
        case PZ_C_CIERRA:
            if (nivel == 0)
                goto mal;
            a = &pila[nivel - 1];
            if (a->cierra != c && !(c == '}' && a->cierra == '`'))
                goto mal;
            p++;
            nivel--;
            if (apuntar) {
                size_t l = p - (s->buf_start + s->pz_tramos[a->tramo].ini);
                if (l < PZ_MINIMO)
                    s->pz_n = a->tramo;    /* (los de dentro son más cortos: ya no estaban) */
                else if (l >= (1u << (32 - PZ_BITS)))
                    goto mal;
                else
                    s->pz_tramos[a->tramo].largo = ((uint32_t)l << PZ_BITS) | a->bits;
            }
            if (nivel == 0) {
                *pbits = a->bits;
                return p;
            }
            pila[nivel - 1].bits |= a->bits & PZ_DE_FUERA;
            if (a->cierra == '`')
                goto plantilla;
            ultimo = c == '}' ? 3 : c == ')' && a->cabeza ? 0 : 1;
            continue;
        case PZ_C_BARRA:
            if (p[1] == '/') {
                for (p += 2; *p != '\n' && *p != '\r'; p++) {
                    if (*p == 0 && p >= fin)
                        break;
                    if (*p == 0xe2 && p[1] == 0x80 && (p[2] == 0xa8 || p[2] == 0xa9))
                        break;
                }
                continue;
            }
            if (p[1] == '*') {
                for (p += 2; !(p[0] == '*' && p[1] == '/'); p++)
                    if (*p == 0 && p >= fin)
                        goto mal;
                p += 2;
                continue;
            }
            if (ultimo == 2) {
                c = js_pz_palabra(pal, npal);
                if (c < 0)
                    goto mal;
                ultimo = c ? 0 : 1;
            } else if (ultimo == 3) {
                /* ("}/x/": una división detrás de un objeto o una expresión regular detrás de un bloque; se toma por
                   división, como is_regexp_allowed, pero no vale para dejarlo para luego) */
                if (nivel > 0)
                    pila[nivel - 1].bits |= PZ_ENTERA;
            }
            if (ultimo == 0) {
                p = js_pz_regexp(p, fin);
                if (!p)
                    goto mal;
                ultimo = 1;
            } else {
                p++;
                if (*p == '=')
                    p++;
                ultimo = 0;
            }
            continue;
        case PZ_C_PUNTO:
            if (pz_clase[p[1]] == PZ_C_CIFRA)
                goto cifra;
            if (p[1] == '.' && p[2] == '.') {
                if (nivel > 0)
                    pila[nivel - 1].bits |= PZ_PUNTOS;
                p += 3;
                ultimo = 0;
                continue;
            }
            p++;
            propiedad = TRUE;
            ultimo = 0;
            /* (lo que va detrás de un punto, salvo espacios y comentarios, es su nombre, o #privado) */
            while (pz_clase[*p] == PZ_C_ESPACIO)
                p++;
            if (pz_clase[*p] != PZ_C_NOMBRE && pz_clase[*p] != PZ_C_ALMOHADILLA)
                goto mal;
            continue;
        case PZ_C_IGUAL:
            p++;
            if (*p == '=') {
                p++;
                if (*p == '=')
                    p++;
            } else if (*p == '>') {
                p++;
            } else if (nivel > 0) {
                pila[nivel - 1].bits |= PZ_IGUAL;
            }
            ultimo = 0;
            continue;
        case PZ_C_OPERADOR:
            if (c == '<' && p[1] == '!' && p[2] == '-' && p[3] == '-' && s->allow_html_comments)
                goto mal;
            p++;
            if (c == '?' && *p == '.' && pz_clase[p[1]] != PZ_C_CIFRA) {
                /* "?.nombre", "?.[" o "?.(" */
                p++;
                while (pz_clase[*p] == PZ_C_ESPACIO)
                    p++;
                propiedad = pz_clase[*p] == PZ_C_NOMBRE || pz_clase[*p] == PZ_C_ALMOHADILLA;
                ultimo = 0;
                continue;
            }
            while (*p == c && c != '!')
                p++;
            if (*p == '=') {
                p++;
                if (*p == '=' && c == '!')
                    p++;
            }
            ultimo = 0;
            continue;
        case PZ_C_SIGNO:
            p++;
            if (*p == c) {
                if (c == '-' && p[1] == '>' && s->allow_html_comments) {
                    /* ("n-->0" no: "-->" al empezar una línea es un comentario de HTML) */
                    for (q = p - 1; q > s->buf_start && (q[-1] == ' ' || q[-1] == '\t'); q--)
                        continue;
                    if (q == s->buf_start || q[-1] == '\n' || q[-1] == '\r' || q[-1] == '/' || q[-1] >= 0x80)
                        goto mal;
                }
                p++;
                ultimo = 1;
            } else {
                if (*p == '=')
                    p++;
                ultimo = 0;
            }
            continue;
        case PZ_C_COMA:
            if (c == ';' && nivel > 0)
                pila[nivel - 1].bits |= PZ_PUNTOYCOMA;
            p++;
            ultimo = 0;
            continue;
        case PZ_C_ALMOHADILLA:
            /* #privado (detrás de un punto, delante de " in " o al declararlo) */
            if (pz_clase[p[1]] != PZ_C_NOMBRE)
                goto mal;
            if (nivel > 0)
                pila[nivel - 1].bits |= PZ_PRIVADO;
            p++;
            propiedad = TRUE;
            goto nombre;
        case PZ_C_ALTO:
            c = unicode_from_utf8(p, UTF8_CHAR_LEN_MAX, &q);
            if (c == CP_LS || c == CP_PS || (c != -1 && lre_is_space(c))) {
                p = q;
                continue;
            }
            if (c == -1 || !lre_js_is_ident_first(c) || nivel == 0)
                goto mal;
            pila[nivel - 1].bits |= PZ_ENTERA;
            /* (seguido, como si fuera la letra de un nombre) */
            p = q;
            for (;;) {
                if (pz_clase[*p] == PZ_C_NOMBRE || pz_clase[*p] == PZ_C_CIFRA) { p++; continue; }
                if (pz_clase[*p] != PZ_C_ALTO)
                    break;
                c = unicode_from_utf8(p, UTF8_CHAR_LEN_MAX, &q);
                if (c == -1)
                    goto mal;
                if (!lre_js_is_ident_next(c))
                    break;
                p = q;
            }
            ultimo = 1;
            propiedad = FALSE;
            continue;
        default:
            goto mal;
        }
    }
 mal:
    if (apuntar)
        s->pz_n = primero;
    return NULL;
}

/* Detrás del cierre de lo que se abre en p, y lo que se sabe de lo de dentro; NULL si no se sabe */
static const uint8_t *js_pz_buscar(JSParseState *s, const uint8_t *p, int *pbits)
{
    uint32_t pos = p - s->buf_start;
    const uint8_t *q;

    if (!s->pz_pila) {
        if (!pz_clase['a'])
            js_pz_clases();
        s->pz_pila = js_malloc_rt(s->ctx->rt, PZ_HONDO * sizeof(*s->pz_pila));
        if (!s->pz_pila)
            return NULL;
    }
    if (pos < s->pz_hasta) {
        int a = 0, b = s->pz_n - 1;
        while (a <= b) {
            int m = (a + b) >> 1;
            uint32_t i = s->pz_tramos[m].ini;
            if (i == pos) {
                *pbits = s->pz_tramos[m].largo & ((1 << PZ_BITS) - 1);
                return p + (s->pz_tramos[m].largo >> PZ_BITS);
            }
            if (i < pos)
                a = m + 1;
            else
                b = m - 1;
        }
        return js_pz_mirar(s, p, NULL, pbits, FALSE, NULL);
    }
    q = js_pz_mirar(s, p, NULL, pbits, TRUE, NULL);
    if (q)
        s->pz_hasta = q - s->buf_start;
    return q;
}

static void js_pz_fin(JSParseState *s)
{
    js_free_rt(s->ctx->rt, s->pz_tramos);
    js_free_rt(s->ctx->rt, s->pz_pila);
    s->pz_tramos = NULL;
    s->pz_pila = NULL;
    s->pz_n = s->pz_cabe = 0;
    s->pz_hasta = 0;
    js_free_rt(s->ctx->rt, s->skip_cache);
    s->skip_cache = NULL;
    s->skip_count = 0;
}
