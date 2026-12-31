/* Tachyon: funciones que se compilan la primera vez que se las llama.
 *
 * Una página carga megas de JavaScript y llama a una parte: compilarlo todo antes de ejecutar nada era lo que más
 * tardaba en un Amiga. Al analizar un script grande, de cada función que no parece que se vaya a llamar ahí mismo se
 * miran sus parámetros, se salta su cuerpo (js_salto.h) y queda una función "perezosa": un JSFunctionBytecode con su
 * texto y las variables de fuera que nombra, sin instrucciones. La primera llamada la compila (js_perezosa_preparar) y
 * el objeto pasa a tener la de verdad.
 *
 * Lo delicado son las variables de fuera: las funciones que la rodean tienen que saber cuáles se usan desde dentro antes
 * de compilarse. Se toman todos los nombres de su texto que sean de alguien de fuera (alguno de más, si dentro hay otra
 * variable con ese nombre: no hace daño). Lo que no se encuentra es global, y se busca al compilarla.
 *
 * En una perezosa, cpool[0] es la función de verdad (JS_NULL hasta que se compila) y cpool[1], lo que hace falta para
 * analizarla (PZ_D_*); así el recolector, JS_WriteObject y JS_ReadObject no tienen que saber nada.
 *
 * Una "diferida" (JS_READ_OBJ_DEFERRED) es una perezosa que ya está compilada: en su primera llamada se lee de la memoria
 * de la que se leyó el script (js_diferida_leer), donde cpool[1] dice.
 *
 * Diferencias con compilarlo todo: un error de sintaxis dentro de una función sale al llamarla, no al cargar el script.
 * Por eso solo en scripts de cierto tamaño (JS_SetLazyFunctions).
 */

#ifndef PZ_FUNCION_MINIMA
#define PZ_FUNCION_MINIMA 200   /* las más cortas, enteras: guardarlas costaría lo mismo */
#endif

#define PZ_D_TIPO(d)      ((d) & 15)
#define PZ_D_EXPRESION    (1 << 4)
#define PZ_D_CASA         (1 << 5)    /* has_home_object */
#define PZ_D_MODULO       (1 << 6)
#define PZ_D_SIN_TEXTO    (1 << 7)    /* sus funciones, sin guardar su texto (JS_STRIP_SOURCE) */
#define PZ_D_PARAM        8           /* de aquí en adelante, dónde empiezan los parámetros en su texto */

/* los nombres que salen en el texto de una función */
static int js_pz_nombre_poner(JSRuntime *rt, JSPzNombres *c, const uint8_t *p, uint32_t n, uint32_t h)
{
    int i, k;
    if (c->n * 2 >= c->huecos) {
        int huecos = c->huecos ? c->huecos * 2 : 256;
        int *idx = js_malloc_rt(rt, huecos * sizeof(*idx));
        JSPzNombre *t = js_realloc_rt(rt, c->t, huecos / 2 * sizeof(*t));
        if (t)
            c->t = t;
        if (!idx || !t) {
            js_free_rt(rt, idx);
            return -1;
        }
        js_free_rt(rt, c->idx);
        c->idx = idx;
        c->huecos = huecos;
        memset(idx, 0, huecos * sizeof(*idx));
        for (i = 0; i < c->n; i++) {
            for (k = (t[i].h ^ (t[i].h >> 15)) & (huecos - 1); idx[k]; k = (k + 1) & (huecos - 1))
                continue;
            idx[k] = i + 1;
            t[i].hueco = k;
        }
    }
    for (k = (h ^ (h >> 15)) & (c->huecos - 1); (i = c->idx[k]) != 0; k = (k + 1) & (c->huecos - 1)) {
        JSPzNombre *e = &c->t[i - 1];
        if (e->h == h && e->n == n && !memcmp(e->p, p, n))
            return 0;
    }
    c->idx[k] = c->n + 1;
    c->t[c->n].p = p;
    c->t[c->n].h = h;
    c->t[c->n].n = n;
    c->t[c->n].hueco = k;
    c->n++;
    return 0;
}

static void js_pz_nombres_vaciar(JSPzNombres *c)
{
    int i;
    for (i = 0; i < c->n; i++)
        c->idx[c->t[i].hueco] = 0;
    c->n = 0;
}

/* lo que comparten todas las funciones de un script mientras se compila (en su GetLineColCache) */
static void js_pz_soltar(GetLineColCache *g)
{
    js_free_rt(g->rt, g->marks);
    js_free_rt(g->rt, g->nombres.t);
    js_free_rt(g->rt, g->nombres.idx);
    js_free_rt(g->rt, g->pila);
    js_texto_soltar(g->rt, g->texto);
    g->texto = NULL;
}

/* ¿Se va a llamar en cuanto se lea? "(function(){...})()", "!function(){...}()": entera. Un argumento, "f(function(){",
   no se sabe: perezosa */
static BOOL js_pz_ya(JSParseState *s, const uint8_t *p)
{
    int c;
    while (p > s->buf_start && pz_clase[p[-1]] == PZ_C_ESPACIO)
        p--;
    if (p == s->buf_start)
        return FALSE;
    c = p[-1];
    if (c == '!' || c == '~' || c == '-' || c == '+')
        return TRUE;
    if (c != '(')
        return FALSE;
    for (p--; p > s->buf_start && pz_clase[p[-1]] == PZ_C_ESPACIO; p--)
        continue;
    if (p == s->buf_start)
        return TRUE;
    c = pz_clase[p[-1]];
    return !(c == PZ_C_NOMBRE || c == PZ_C_CIFRA || c == PZ_C_ALTO || p[-1] == ')' || p[-1] == ']');
}

/* s->token es la "{" del cuerpo de fd: ¿se deja para cuando se la llame? *pfin, detrás de su "}" */
static BOOL js_pz_conviene(JSParseState *s, JSFunctionDef *fd, const uint8_t *ptr, const uint8_t **pfin)
{
    const uint8_t *p = s->token.ptr, *fin, *q;
    JSFunctionDef *f;
    int bits, b;

    if (!s->pz_activas || fd->es_perezosa || fd->strip_debug || s->token.val != '{' || fd->func_type > JS_PARSE_FUNC_METHOD)
        return FALSE;
    fin = js_pz_buscar(s, p, &bits);
    if (!fin || fin - p < PZ_FUNCION_MINIMA)
        return FALSE;
    q = ptr + fd->pz_param;
    if (*q == '(') {
        if (!js_pz_buscar(s, q, &b))
            return FALSE;
        bits |= b;
    } else if (pz_clase[*q] != PZ_C_NOMBRE) {
        return FALSE;
    }
    if ((bits & PZ_ENTERA)
        || ((bits & PZ_SUPER) && fd->super_allowed)
        || ((bits & PZ_NEW_TARGET) && fd->func_type == JS_PARSE_FUNC_ARROW && fd->new_target_allowed)
        || ((bits & PZ_PRIVADO) && s->pz_clases > 0)
#ifndef PZ_TODAS    /* (para las pruebas) */
        || ((fd->func_type == JS_PARSE_FUNC_EXPR || fd->func_type == JS_PARSE_FUNC_ARROW) && js_pz_ya(s, ptr))
#endif
        )
        return FALSE;
    /* (dentro de un with, cada nombre puede ser de su objeto) */
    for (f = fd->parent; f; f = f->parent)
        if (f->has_with)
            return FALSE;
    /* "use strict" */
    for (q = p + 1;; q++) {
        if (pz_clase[*q] == PZ_C_ESPACIO)
            continue;
        if (*q != '/')
            break;
        if (q[1] == '/') {
            while (*q && *q != '\n' && *q != '\r')
                q++;
            q--;
        } else if (q[1] == '*') {
            for (q += 2; !(q[0] == '*' && q[1] == '/'); q++)
                if (q >= fin)
                    return FALSE;
            q++;
        } else {
            break;
        }
    }
    if (pz_clase[*q] == PZ_C_TEXTO) {
        if (memcmp(q + 1, "use strict", 10) || q[11] != *q || !fd->has_simple_parameter_list)
            return FALSE;
        fd->js_mode |= JS_MODE_STRICT;
    }
    *pfin = fin;
    return TRUE;
}

/* TRUE si fd no tiene ninguna variable con ese nombre, en ningún ámbito, ni un with (con pocas no se mira: FALSE) */
static BOOL js_sin_var(JSContext *ctx, JSFunctionDef *fd, JSAtom name)
{
    uint32_t h;
    int i;
    if (fd->var_count < VARS_HTAB_MIN || fd->has_with || fd->has_parameter_expressions ||
        (!fd->vars_htab && vars_htab_build(ctx, fd)))
        return FALSE;
    h = vars_htab_hash(name, fd->vars_htab_size);
    while ((i = fd->vars_htab[h]) >= 0) {
        if (fd->vars[i].var_name == name)
            return FALSE;
        h = (h + 1) & (fd->vars_htab_size - 1);
    }
    return TRUE;
}

/* La primera de closure_var con ese nombre, o -1: find_closure_var con una tabla. Solo en la función de más afuera, que
   las tiene por miles (todas las globales que se nombran) y se le añaden al final */
static int js_cv_buscar(JSContext *ctx, JSFunctionDef *fd, JSAtom name)
{
    uint32_t h;
    int i, size;
    if (fd->closure_var_count < 16)
        return find_closure_var(ctx, fd, name);
    if (fd->closure_var_count * 2 > fd->cv_htab_size) {
        int *t;
        for (size = 64; size < fd->closure_var_count * 4; size <<= 1)
            continue;
        t = js_malloc_rt(ctx->rt, size * sizeof(*t));
        if (!t)
            return find_closure_var(ctx, fd, name);
        memset(t, 0xff, size * sizeof(*t));
        js_free_rt(ctx->rt, fd->cv_htab);
        fd->cv_htab = t;
        fd->cv_htab_size = size;
        fd->cv_htab_n = 0;
    }
    for (; fd->cv_htab_n < fd->closure_var_count; fd->cv_htab_n++) {
        JSAtom n1 = fd->closure_var[fd->cv_htab_n].var_name;
        h = vars_htab_hash(n1, fd->cv_htab_size);
        while ((i = fd->cv_htab[h]) >= 0 && fd->closure_var[i].var_name != n1)
            h = (h + 1) & (fd->cv_htab_size - 1);
        if (i < 0)
            fd->cv_htab[h] = fd->cv_htab_n;
    }
    h = vars_htab_hash(name, fd->cv_htab_size);
    while ((i = fd->cv_htab[h]) >= 0) {
        if (fd->closure_var[i].var_name == name)
            return i;
        h = (h + 1) & (fd->cv_htab_size - 1);
    }
    return -1;
}

static BOOL js_pz_es_objeto(JSAtom n)
{
    return n == JS_ATOM__var_ || n == JS_ATOM__arg_var_ || n == JS_ATOM__with_;
}

/* Las variables de las funciones de fuera que nombra la perezosa s, a su closure_var: lo que hace resolve_scope_var con
   cada una, pero todas a la vez y sin escribir instrucciones. Función a función hacia fuera, para que los objetos de
   variables de un eval queden en su orden. 0, o -1 con una excepción */
static int js_pz_capturar(JSContext *ctx, JSFunctionDef *s)
{
    JSRuntime *rt = ctx->rt;
    GetLineColCache *g = s->get_line_col_cache;
    JSPzNombres *c = &g->nombres;
    JSParseState s1;
    JSFunctionDef *fd;
    JSVarDef *vd;
    JSAtom *pend, a;
    BOOL flecha = s->func_type == JS_PARSE_FUNC_ARROW, is_arg_scope;
    int n = 0, i, j, k, idx, idx1, var_idx, scope_level, bits, ret = -1;

    /* los nombres */
    if (!g->pila) {
        g->pila = js_malloc(ctx, PZ_HONDO * sizeof(JSPzAbierto));
        if (!g->pila)
            return -1;
    }
    memset(&s1, 0, sizeof(s1));
    s1.ctx = ctx;
    s1.buf_start = g->buf_start + (s->source - g->texto_ini);
    s1.buf_end = s1.buf_start + s->source_len;
    s1.pz_pila = g->pila;
    if (!js_pz_mirar(&s1, s1.buf_start + s->pz_param, s1.buf_end, &bits, FALSE, c)) {
        if (c->n)
            js_pz_nombres_vaciar(c);
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    if (c->n == 0)
        return 0;
    pend = js_malloc(ctx, c->n * sizeof(*pend));
    if (!pend) {
        js_pz_nombres_vaciar(c);
        return -1;
    }
    for (i = 0; i < c->n; i++) {
        /* (si nadie ha creado ese nombre, no hay ninguna variable que se llame así) */
        a = __JS_FindAtom(rt, (const char *)c->t[i].p, c->t[i].n, JS_ATOM_TYPE_STRING);
        if (a == JS_ATOM_NULL)
            continue;
        if (a <= JS_ATOM_LAST_KEYWORD ? !(a == JS_ATOM_this && flecha) : a == JS_ATOM_arguments && !flecha)
            continue;
        for (j = 0; j < s->arg_count && s->args[j].var_name != a; j++)
            continue;
        if (j == s->arg_count)
            for (j = 0; j < s->var_count && s->vars[j].var_name != a; j++)
                continue;
        else
            j = -1;
        if (j < 0 || j < s->var_count || (s->is_func_expr && s->func_name == a)) {
            JS_FreeAtom(ctx, a);
            continue;
        }
        pend[n++] = a;
    }
    js_pz_nombres_vaciar(c);

    for (fd = s; fd->parent && n > 0;) {
        scope_level = fd->parent_scope_level;
        fd = fd->parent;
        is_arg_scope = FALSE;
        if (fd->has_parameter_expressions) {
            for (idx = fd->scopes[scope_level].first; idx >= 0; idx = fd->vars[idx].scope_next)
                continue;
            is_arg_scope = idx == ARG_SCOPE_END;
        }
        for (i = k = 0; i < n; i++) {
            a = pend[i];
            var_idx = -1;
            if (!js_sin_var(ctx, fd, a)) {
                for (idx = fd->scopes[scope_level].first; idx >= 0; idx = vd->scope_next) {
                    vd = &fd->vars[idx];
                    if (vd->var_name == a) {
                        var_idx = idx;
                        break;
                    }
                }
            }
            if (var_idx < 0 && !is_arg_scope)
                var_idx = find_var(ctx, fd, a);
            if (var_idx < 0 && a == JS_ATOM_this)
                var_idx = resolve_pseudo_var(ctx, fd, a);
            if (var_idx < 0 && a == JS_ATOM_arguments && fd->has_arguments_binding)
                var_idx = add_arguments_var(ctx, fd);
            if (var_idx < 0 && fd->is_func_expr && fd->func_name == a)
                var_idx = add_func_var(ctx, fd, a);
            if (var_idx < 0) {
                pend[k++] = a;
                continue;
            }
            if (var_idx & ARGUMENT_VAR_OFFSET) {
                capture_var(fd, &fd->args[var_idx - ARGUMENT_VAR_OFFSET]);
                idx = get_closure_var(ctx, s, fd, JS_CLOSURE_ARG, var_idx - ARGUMENT_VAR_OFFSET, a, FALSE, FALSE,
                                      JS_VAR_NORMAL);
            } else {
                vd = &fd->vars[var_idx];
                capture_var(fd, vd);
                idx = get_closure_var(ctx, s, fd, JS_CLOSURE_LOCAL, var_idx, a, vd->is_const, vd->is_lexical,
                                      vd->var_kind);
            }
            JS_FreeAtom(ctx, a);
            if (idx < 0) {
                for (i++; i < n; i++)
                    pend[k++] = pend[i];
                n = k;
                goto fin;
            }
        }
        n = k;
        /* los objetos de variables de sus eval */
        for (j = 0; j < 2; j++) {
            var_idx = j ? fd->arg_var_object_idx : is_arg_scope ? -1 : fd->var_object_idx;
            if (var_idx < 0)
                continue;
            vd = &fd->vars[var_idx];
            capture_var(fd, vd);
            if (get_closure_var(ctx, s, fd, JS_CLOSURE_LOCAL, var_idx, vd->var_name, FALSE, FALSE, JS_VAR_NORMAL) < 0)
                goto fin;
        }
        if (fd->is_eval)
            break;
    }
    if (n > 0 && (fd->is_eval || fd->es_perezosa)) {
        for (idx1 = 0; fd->cv_objetos && idx1 < fd->closure_var_count; idx1++)
            if (js_pz_es_objeto(fd->closure_var[idx1].var_name))
                break;
        if (!fd->cv_objetos || idx1 == fd->closure_var_count)
            idx1 = -1;
        for (i = 0, j = 0; idx1 < 0 ? i < n : j < fd->closure_var_count; i++, j++) {
            JSClosureVar *cv;
            JSClosureTypeEnum tipo;
            if (idx1 < 0) {
                k = js_cv_buscar(ctx, fd, pend[i]);
                if (k < 0)
                    continue;
            } else {
                /* (con objetos de variables, en el orden de closure_var) */
                k = j;
                if (!js_pz_es_objeto(fd->closure_var[k].var_name)) {
                    int m;
                    for (m = 0; m < n && pend[m] != fd->closure_var[k].var_name; m++)
                        continue;
                    if (m == n)
                        continue;
                }
            }
            cv = &fd->closure_var[k];
            tipo = cv->closure_type == JS_CLOSURE_GLOBAL || cv->closure_type == JS_CLOSURE_GLOBAL_DECL ||
                cv->closure_type == JS_CLOSURE_GLOBAL_REF ? JS_CLOSURE_GLOBAL_REF : JS_CLOSURE_REF;
            if (get_closure_var(ctx, s, fd, tipo, k, cv->var_name, cv->is_const, cv->is_lexical, cv->var_kind) < 0)
                goto fin;
        }
    }
    ret = 0;
 fin:
    for (i = 0; i < n; i++)
        JS_FreeAtom(ctx, pend[i]);
    js_free(ctx, pend);
    return ret;
}

/* js_create_function de una perezosa */
static JSValue js_crear_perezosa(JSContext *ctx, JSFunctionDef *fd)
{
    JSFunctionBytecode *b;
    int d, cpool_offset, closure_var_offset, byte_code_offset;

    if (js_pz_capturar(ctx, fd))
        goto fail;
    compute_pc2line_info(fd);
    if (dbuf_error(&fd->pc2line)) {
        JS_ThrowOutOfMemory(ctx);
        goto fail;
    }
    cpool_offset = sizeof(*b);
    closure_var_offset = cpool_offset + 2 * sizeof(JSValue);
    byte_code_offset = closure_var_offset + fd->closure_var_count * sizeof(*b->closure_var);
    b = js_mallocz(ctx, byte_code_offset + 1);
    if (!b)
        goto fail;
    js_rc(b)->ref_count = 1;
    b->perezosa = 1;
    b->byte_code_buf = (uint8_t *)b + byte_code_offset;
    b->byte_code_len = 1;
    b->byte_code_buf[0] = OP_return_undef;
    b->stack_size = 1;
    b->func_name = JS_DupAtom(ctx, fd->func_name);
    b->defined_arg_count = fd->defined_arg_count;
    d = fd->func_type | (fd->pz_param << PZ_D_PARAM);
    if (fd->is_func_expr) d |= PZ_D_EXPRESION;
    if (fd->has_home_object) d |= PZ_D_CASA;
    if (fd->pz_modulo) d |= PZ_D_MODULO;
    if (fd->strip_source) d |= PZ_D_SIN_TEXTO;
    b->cpool = (JSValue *)((uint8_t *)b + cpool_offset);
    b->cpool_count = 2;
    b->cpool[0] = JS_NULL;
    b->cpool[1] = JS_NewInt32(ctx, d);
    b->closure_var_count = fd->closure_var_count;
    if (b->closure_var_count) {
        b->closure_var = (JSClosureVar *)((uint8_t *)b + closure_var_offset);
        memcpy(b->closure_var, fd->closure_var, b->closure_var_count * sizeof(*b->closure_var));
        fd->closure_var_count = 0;  /* (los nombres son ahora de b) */
    }
    b->has_debug = 1;
    b->debug.filename = JS_DupAtom(ctx, fd->filename);
    b->debug.pc2line_len = fd->pc2line.size;
    b->debug.pc2line_buf = js_realloc(ctx, fd->pc2line.buf, fd->pc2line.size);
    if (!b->debug.pc2line_buf)
        b->debug.pc2line_buf = fd->pc2line.buf;
    fd->pc2line.buf = NULL;
    fd->pc2line.size = fd->pc2line.allocated_size = 0;
    b->debug.source = fd->source;
    b->debug.source_len = fd->source_len;
    b->debug.texto = js_texto_dup(fd->get_line_col_cache->texto);
    b->has_prototype = fd->has_prototype;
    b->has_simple_parameter_list = fd->has_simple_parameter_list;
    b->js_mode = fd->js_mode;
    b->func_kind = fd->func_kind;
    b->need_home_object = fd->need_home_object;
    b->new_target_allowed = fd->new_target_allowed;
    b->super_call_allowed = fd->super_call_allowed;
    b->super_allowed = fd->super_allowed;
    b->arguments_allowed = fd->arguments_allowed;
    b->realm = JS_DupContext(ctx);
    add_gc_object(ctx->rt, &b->header, JS_GC_OBJ_TYPE_FUNCTION_BYTECODE);
    js_free_function_def(ctx, fd);
    return JS_MKPTR(JS_TAG_FUNCTION_BYTECODE, b);
 fail:
    js_free_function_def(ctx, fd);
    return JS_EXCEPTION;
}

/* Compila la perezosa b y la deja en su cpool[0]. 0, o -1 con una excepción (y b, como estaba) */
static int js_diferida_leer(JSFunctionBytecode *b);

static int js_perezosa_compilar(JSFunctionBytecode *b)
{
    JSContext *ctx = b->realm;
    JSParseState s1, *s = &s1;
    JSFunctionDef *fd;
    JSFunctionBytecode *r;
    JSValue f = JS_EXCEPTION;
    const char *nombre;
    uint32_t linea = 0, columna = 0;
    int d = JS_VALUE_GET_INT(b->cpool[1]), i, n, quitar = ctx->rt->strip_flags;
    char *texto, *copia = NULL, *fin_texto, era;
    JSParseFunctionEnum tipo = PZ_D_TIPO(d);

    if (!b->debug.source) {
        JS_ThrowInternalError(ctx, "lazy function without its source");
        return -1;
    }
    nombre = JS_AtomToCString(ctx, b->debug.filename);
    if (!nombre)
        return -1;
    texto = b->debug.source;
    if (b->debug.texto->z) {
        texto = copia = js_texto_copia(ctx, b->debug.texto, b->debug.source, b->debug.source_len);
        if (!copia) {
            JS_FreeCString(ctx, nombre);
            return -1;
        }
    }
    fin_texto = texto + b->debug.source_len;
    era = *fin_texto;
    *fin_texto = '\0';    /* (el analizador para en un 0; detrás sigue el resto del script) */
    js_parse_init(ctx, s, texto, b->debug.source_len, nombre);
    s->get_line_col_cache.texto = js_texto_dup(b->debug.texto);
    s->get_line_col_cache.texto_ini = b->debug.source;
    n = get_leb128(&linea, b->debug.pc2line_buf, b->debug.pc2line_buf + b->debug.pc2line_len);
    if (n > 0)
        get_leb128(&columna, b->debug.pc2line_buf + n, b->debug.pc2line_buf + b->debug.pc2line_len);
    s->get_line_col_cache.line_num = s->get_line_col_cache.base_line_num = linea;
    s->get_line_col_cache.col_num = s->get_line_col_cache.base_col_num = columna;
    s->is_module = (d & PZ_D_MODULO) != 0;
    s->allow_html_comments = !s->is_module;
    s->pz_activas = TRUE;

    ctx->rt->strip_flags = d & PZ_D_SIN_TEXTO ? JS_STRIP_SOURCE : 0;
    fd = js_new_function_def(ctx, NULL, FALSE, (d & PZ_D_EXPRESION) != 0, nombre, s->buf_start, &s->get_line_col_cache);
    if (!fd)
        goto fin;
    s->cur_func = fd;
    fd->es_perezosa = TRUE;
    fd->strip_source = TRUE;    /* (su texto ya está: pasa de b a ella) */
    fd->js_mode = b->js_mode;
    fd->func_name = JS_DupAtom(ctx, b->func_name);
    fd->func_kind = b->func_kind;
    fd->func_type = tipo;
    fd->has_prototype = b->has_prototype;
    fd->has_home_object = (d & PZ_D_CASA) != 0;
    fd->need_home_object = b->need_home_object;
    fd->has_arguments_binding = fd->has_this_binding = tipo != JS_PARSE_FUNC_ARROW;
    fd->new_target_allowed = b->new_target_allowed;
    fd->super_call_allowed = b->super_call_allowed;
    fd->super_allowed = b->super_allowed;
    fd->arguments_allowed = b->arguments_allowed;
    n = b->closure_var_count;
    if (n) {
        fd->closure_var = js_malloc(ctx, n * sizeof(*fd->closure_var));
        if (!fd->closure_var)
            goto mal;
        memcpy(fd->closure_var, b->closure_var, n * sizeof(*fd->closure_var));
        fd->closure_var_size = fd->closure_var_count = n;
        for (i = 0; i < n; i++) {
            JS_DupAtom(ctx, fd->closure_var[i].var_name);
            if (js_pz_es_objeto(fd->closure_var[i].var_name))
                fd->cv_objetos = TRUE;
        }
    }
    s->buf_ptr += d >> PZ_D_PARAM;
    if (next_token(s) || js_parse_function_cuerpo(s, fd, tipo, fd->func_kind, fd->func_name, s->buf_start))
        goto mal;
    if (s->token.val != TOK_EOF) {
        js_parse_error(s, "unexpected end of function");
        goto mal;
    }
    js_pz_fin(s);
    f = js_create_function(ctx, fd);
    fd = NULL;
    if (0) {
 mal:
        js_pz_fin(s);
        js_free_function_def(ctx, fd);
    }
 fin:
    free_token(s, &s->token);
    ctx->rt->strip_flags = quitar;
    *fin_texto = era;
    b->debug.texto->hechas += b->debug.source_len;
    js_pz_soltar(&s->get_line_col_cache);
    js_free(ctx, copia);
    JS_FreeCString(ctx, nombre);
    if (JS_IsException(f))
        return -1;
    r = JS_VALUE_GET_PTR(f);
    if (d & PZ_D_SIN_TEXTO) {
        js_texto_soltar(ctx->rt, b->debug.texto);
    } else {
        r->debug.source = b->debug.source;
        r->debug.source_len = b->debug.source_len;
        r->debug.texto = b->debug.texto;
    }
    b->debug.texto = NULL;
    b->debug.source = NULL;
    b->debug.source_len = 0;
    b->cpool[0] = f;
    return 0;
}

/* p, una función perezosa a la que se llama: la compila si nadie la ha llamado aún y le pone la de verdad. 0, o -1 con
   una excepción */
static int js_perezosa_preparar(JSContext *ctx, JSObject *p)
{
    JSFunctionBytecode *b = p->u.func.function_bytecode, *r;
    int i, n = b->closure_var_count;

    if (js_check_stack_overflow(ctx->rt, 4096)) {
        JS_ThrowStackOverflow(ctx);
        return -1;
    }
    if (JS_VALUE_GET_TAG(b->cpool[0]) != JS_TAG_FUNCTION_BYTECODE &&
        (b->diferida ? js_diferida_leer(b) : js_perezosa_compilar(b)))
        return -1;
    r = JS_VALUE_GET_PTR(b->cpool[0]);
    if (r->closure_var_count > n) {
        /* las globales que solo nombra ella */
        JSVarRef **v = js_realloc(ctx, p->u.func.var_refs, r->closure_var_count * sizeof(*v));
        if (!v)
            return -1;
        p->u.func.var_refs = v;
        for (i = n; i < r->closure_var_count; i++) {
            v[i] = js_closure_global_var(b->realm, &r->closure_var[i]);
            if (!v[i]) {
                while (i-- > n)
                    free_var_ref(ctx->rt, v[i]);
                return -1;
            }
        }
    }
    js_rc(r)->ref_count++;
    p->u.func.function_bytecode = r;
    JS_FreeValue(ctx, JS_MKPTR(JS_TAG_FUNCTION_BYTECODE, b));
    return 0;
}
