/* Las letras vectoriales del Amiga (CGTriumvirate, CGTimes, LetterGothic), ya dibujadas, en disco. Al abrir una a un tamano,
   el sistema dibuja sus 256 letras: entre 80 y 220 ms cada una, y una pagina lleva hasta diez. La primera de cada sesion las
   esperaba todas. Se guardan tal como quedan en memoria (TextFont) y la vez siguiente se leen. El fichero apunta la fecha y el
   tamano del .otag del que salieron: con otra letra instalada con ese nombre, se vuelve a hacer. Solo en 68k: las de OS4 y
   MorphOS, con sus grises, no son planos de un bit. */
#if defined(__amigaos__) && !defined(__amigaos4__) && !defined(__MORPHOS__)
#include <proto/graphics.h>
#include <exec/memory.h>
#include <dos/dos.h>

typedef struct _LetraDisco {
    struct _LetraDisco *sig;
    struct TextFont tf;
} _LetraDisco;
static _LetraDisco *_letras_disco;

typedef struct {
    ULONG marca, largo;               /* (el tamano y la fecha del .otag) */
    struct DateStamp fecha;
    ULONG datos;                      /* lo que va detras: CharLoc, CharSpace, CharKern y los planos */
    UWORD alto, ancho, base, corrido, modulo;
    UBYTE estilo, marcas, lo, hi, espacios, kern;
} _LetraCab;
#define _LETRA_MARCA 0x4c455431UL     /* LET1 */
#define _LETRA_DATOS 262144UL

static LONG _letra_origen(STRPTR origen, _LetraCab *c) {
    BPTR l = Lock(origen, ACCESS_READ);
    struct FileInfoBlock *fib;
    LONG r = 0;
    if (!l) return 0;
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (fib && Examine(l, fib)) {
        c->largo = (ULONG)fib->fib_Size;
        c->fecha = fib->fib_Date;
        r = 1;
    }
    if (fib) FreeDosObject(DOS_FIB, fib);
    UnLock(l);
    return r;
}

static ULONG _letra_datos(const _LetraCab *c) {
    ULONG n = (ULONG)c->hi - c->lo + 2;
    return n * 4 + (c->espacios ? n * 2 : 0) + (c->kern ? n * 2 : 0) + (ULONG)c->modulo * c->alto;
}

/* La letra guardada en fichero, hecha desde origen; 0 si no esta, si es de otra o si no esta entera */
LONG letra_de_disco(STRPTR fichero, STRPTR origen) {
    _LetraCab c, o;
    _LetraDisco *l = NULL;
    BPTR fh = Open(fichero, MODE_OLDFILE);
    if (!fh) return 0;
    if (Read(fh, &c, sizeof c) == sizeof c && c.marca == _LETRA_MARCA && c.hi >= c.lo && c.alto && c.datos <= _LETRA_DATOS
        && c.datos == _letra_datos(&c) && _letra_origen(origen, &o) && o.largo == c.largo
        && !memcmp(&o.fecha, &c.fecha, sizeof o.fecha)
        && (l = (_LetraDisco *)AllocVec(sizeof *l + c.datos + 8, MEMF_PUBLIC | MEMF_CLEAR))) {
        UBYTE *p = (UBYTE *)(l + 1);
        ULONG n = (ULONG)c.hi - c.lo + 2;
        if (Read(fh, p, (LONG)c.datos) == (LONG)c.datos) {
            struct TextFont *f = &l->tf;
            f->tf_Message.mn_Node.ln_Type = NT_FONT;
            f->tf_Message.mn_Node.ln_Name = (char *)"tachyon.font";
            f->tf_YSize = c.alto;
            f->tf_Style = c.estilo;
            f->tf_Flags = c.marcas;
            f->tf_XSize = c.ancho;
            f->tf_Baseline = c.base;
            f->tf_BoldSmear = c.corrido;
            f->tf_Accessors = 1;
            f->tf_LoChar = c.lo;
            f->tf_HiChar = c.hi;
            f->tf_Modulo = c.modulo;
            f->tf_CharLoc = p;
            p += n * 4;
            if (c.espacios) { f->tf_CharSpace = p; p += n * 2; }
            if (c.kern) { f->tf_CharKern = p; p += n * 2; }
            f->tf_CharData = p;
            l->sig = _letras_disco;
            _letras_disco = l;
        } else {
            FreeVec(l);
            l = NULL;
        }
    }
    Close(fh);
    return l ? (LONG)&l->tf : 0;
}

/* La letra f, hecha desde origen, a su fichero: por un nombre aparte y luego al de verdad (dos Tachyon a la vez).
   1 si queda, 0 si no se ha podido escribir (no hay cajon), -1 si no es de las que se guardan */
LONG letra_a_disco(LONG letra, STRPTR fichero, STRPTR origen) {
    struct TextFont *f = (struct TextFont *)letra;
    _LetraCab c;
    ULONG n;
    BPTR fh;
    LONG bien;
    char nuevo[120];
    if (!f || (f->tf_Style & FSF_COLORFONT) || f->tf_HiChar < f->tf_LoChar || !f->tf_CharLoc || !f->tf_CharData
        || strlen((char *)fichero) > 110) return -1;
    memset(&c, 0, sizeof c);
    if (!_letra_origen(origen, &c)) return -1;
    c.marca = _LETRA_MARCA;
    c.alto = f->tf_YSize;
    c.ancho = f->tf_XSize;
    c.base = f->tf_Baseline;
    c.corrido = f->tf_BoldSmear;
    c.modulo = f->tf_Modulo;
    c.estilo = f->tf_Style;
    c.marcas = f->tf_Flags & ~(FPF_ROMFONT | FPF_DISKFONT | FPF_REMOVED);
    c.lo = f->tf_LoChar;
    c.hi = f->tf_HiChar;
    c.espacios = f->tf_CharSpace != NULL;
    c.kern = f->tf_CharKern != NULL;
    c.datos = _letra_datos(&c);
    if (c.datos > _LETRA_DATOS) return -1;
    n = (ULONG)c.hi - c.lo + 2;
    strcpy(nuevo, (char *)fichero);
    strcat(nuevo, ".nuevo");
    fh = Open((STRPTR)nuevo, MODE_NEWFILE);
    if (!fh) return 0;
    bien = Write(fh, &c, sizeof c) == sizeof c && Write(fh, f->tf_CharLoc, (LONG)(n * 4)) == (LONG)(n * 4)
        && (!c.espacios || Write(fh, f->tf_CharSpace, (LONG)(n * 2)) == (LONG)(n * 2))
        && (!c.kern || Write(fh, f->tf_CharKern, (LONG)(n * 2)) == (LONG)(n * 2))
        && Write(fh, f->tf_CharData, (LONG)c.modulo * c.alto) == (LONG)c.modulo * c.alto;
    Close(fh);
    if (bien) {
        DeleteFile(fichero);
        bien = Rename((STRPTR)nuevo, fichero) != 0;
    }
    if (!bien) DeleteFile((STRPTR)nuevo);
    return bien;
}

/* Todas las leidas, fuera: al acabar, con las ventanas ya cerradas */
void letras_disco_soltar(void) {
    struct GfxBase *GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 36);
    while (_letras_disco) {
        _LetraDisco *l = _letras_disco;
        _letras_disco = l->sig;
        if (GfxBase) StripFont(&l->tf);
        FreeVec(l);
    }
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
}
#else
LONG letra_de_disco(STRPTR fichero, STRPTR origen) { (void)fichero; (void)origen; return 0; }
LONG letra_a_disco(LONG letra, STRPTR fichero, STRPTR origen) { (void)letra; (void)fichero; (void)origen; return -1; }
void letras_disco_soltar(void) {}
#endif
