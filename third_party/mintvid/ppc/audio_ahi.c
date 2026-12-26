/* El sonido de MintVID en PowerPC (AmigaOS 4 y MorphOS): la interfaz de amiga/mr_audio.h (la de Paula en el Amiga de
   68000) sobre ahi.device. El PCM de 16 bits del decodificador va a una cola de dos segundos y un proceso se lo da a
   AHI en trozos de 20 ms, dos a la vez, para que la página o el vídeo puedan tardar sin que se corte. El reloj maestro
   (audio_elapsed_ms) es lo que AHI ya ha tocado, y entre trozo y trozo, el tiempo que pasa. Sin AHI o sin una salida
   elegida en sus preferencias, audio_open da NULL y el vídeo va con su propio reloj. */
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <exec/types.h>
#include <dos/dostags.h>
#include <devices/ahi.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "mr_audio.h"

#define COLA_MS 2000u
#define TROZO_MS 20u

struct mr_audio {
    unsigned rate;
    int canales;                  /* los de la salida (1 o 2) */
    int bits;                     /* los del PCM de audio_write (8 o 16) */
    unsigned trozo, cabe;         /* en muestras (de todos los canales) */
    short *cola;                  /* un anillo: de sale a entra, contadas desde el principio */
    volatile uint32_t entra, sale;
    volatile uint32_t tocadas;    /* las que AHI ha terminado */
    volatile uint32_t dadas;      /* las que se le han dado */
    volatile int sonando, volumen, fin, estado;     /* estado: 1 abriéndose, 2 en marcha, 0 acabado */
    uint64_t base_us;             /* lo tocado en vueltas enteras del contador (audio_tocado_us) */
    uint32_t vistas;              /* las tocadas la última vez que se miró, y cuándo cambiaron */
    uint64_t cuando_us;
    short *buf[2];
};

static mr_audio *volatile audio_nuevo;

static uint64_t ahora_us(void)
{
    struct timeval t;
    gettimeofday(&t, NULL);
    return (uint64_t)t.tv_sec * 1000000u + (unsigned long)t.tv_usec;
}

/* Hasta un trozo de la cola en b; cuántas muestras */
static uint32_t audio_saca(mr_audio *a, short *b)
{
    uint32_t n, i, p;
    Forbid();                                       /* (audio_flush la vacía desde el programa) */
    n = a->entra - a->sale;
    if (n > a->trozo) n = a->trozo;
    p = a->sale % a->cabe;
    i = a->cabe - p < n ? a->cabe - p : n;
    memcpy(b, a->cola + p * a->canales, i * a->canales * 2);
    if (i < n) memcpy(b + i * a->canales, a->cola, (n - i) * a->canales * 2);
    a->sale += n;
    a->dadas += n;
    Permit();
    return n;
}

static void audio_proceso(void)
{
    mr_audio *a = audio_nuevo;
    struct MsgPort *port;
    struct AHIRequest *io[2] = { NULL, NULL };
    uint32_t dentro[2] = { 0, 0 };                  /* las muestras que lleva cada petición en marcha */
    int k, abierto = 0;
    audio_nuevo = NULL;
    port = CreateMsgPort();
    if (port && (io[0] = (struct AHIRequest *)CreateIORequest(port, sizeof(struct AHIRequest))) &&
        (io[1] = (struct AHIRequest *)CreateIORequest(port, sizeof(struct AHIRequest)))) {
        for (k = 0; k < 4 && !abierto; k++) {       /* (la primera unidad con una salida en sus preferencias) */
            io[0]->ahir_Version = 4;
            abierto = !OpenDevice((CONST_STRPTR)"ahi.device", k, (struct IORequest *)io[0], 0);
        }
        if (abierto) {
            struct Message m = io[1]->ahir_Std.io_Message;
            CopyMem(io[0], io[1], sizeof(struct AHIRequest));
            io[1]->ahir_Std.io_Message = m;
        }
    }
    if (abierto) {
        a->estado = 2;
        k = 0;
        while (!a->fin) {
            struct AHIRequest *r = io[k];
            uint32_t n;
            if (dentro[k]) {
                WaitIO((struct IORequest *)r);
                a->tocadas += dentro[k];
                dentro[k] = 0;
            }
            n = a->sonando ? audio_saca(a, a->buf[k]) : 0;
            if (!n) {                               /* (en pausa o sin nada: lo que quede sonando acaba en su vuelta) */
                if (!dentro[k ^ 1]) Delay(1);
                k ^= 1;
                continue;
            }
            r->ahir_Std.io_Message.mn_Node.ln_Pri = 0;
            r->ahir_Std.io_Command = CMD_WRITE;
            r->ahir_Std.io_Data = a->buf[k];
            r->ahir_Std.io_Length = n * a->canales * 2;
            r->ahir_Std.io_Offset = 0;
            r->ahir_Frequency = a->rate;
            r->ahir_Type = a->canales == 2 ? AHIST_S16S : AHIST_M16S;
            r->ahir_Volume = (Fixed)a->volumen * 0x400;
            r->ahir_Position = 0x8000;
            r->ahir_Link = dentro[k ^ 1] ? io[k ^ 1] : NULL;
            SendIO((struct IORequest *)r);
            dentro[k] = n;
            k ^= 1;
        }
        for (k = 0; k < 2; k++)
            if (dentro[k]) { AbortIO((struct IORequest *)io[k]); WaitIO((struct IORequest *)io[k]); }
        CloseDevice((struct IORequest *)io[0]);
    }
    if (io[1]) DeleteIORequest((struct IORequest *)io[1]);
    if (io[0]) DeleteIORequest((struct IORequest *)io[0]);
    if (port) DeleteMsgPort(port);
    Forbid();                                       /* (hasta que el proceso acabe: su código es del programa) */
    a->estado = 0;
}

static void audio_suelta(mr_audio *a)
{
    free(a->cola);
    free(a->buf[0]);
    free(a->buf[1]);
    free(a);
}

mr_audio *audio_open(unsigned rate, int channels, int bits)
{
    mr_audio *a;
    if (rate < 1000 || channels < 1 || (bits != 8 && bits != 16)) return NULL;
    if (!(a = (mr_audio *)calloc(1, sizeof *a))) return NULL;
    a->rate = rate;
    a->canales = channels > 2 ? 2 : channels;
    a->bits = bits;
    a->volumen = 64;
    a->trozo = rate * TROZO_MS / 1000u;
    a->cabe = rate * (COLA_MS / 1000u);
    a->cola = (short *)malloc(a->cabe * a->canales * 2);
    a->buf[0] = (short *)malloc(a->trozo * a->canales * 2);
    a->buf[1] = (short *)malloc(a->trozo * a->canales * 2);
    if (!a->cola || !a->buf[0] || !a->buf[1]) { audio_suelta(a); return NULL; }
    a->estado = 1;
    audio_nuevo = a;
    if (!CreateNewProcTags(NP_Entry, (ULONG)audio_proceso, NP_Name, (ULONG)"Tachyon sonido", NP_Priority, 20,
                           NP_StackSize, 65536,
#ifdef __MORPHOS__
                           NP_CodeType, CODETYPE_PPC,
#endif
                           TAG_DONE)) a->estado = 0;
    while (a->estado == 1) Delay(1);
    if (a->estado != 2) { audio_suelta(a); return NULL; }
    return a;
}

/* (lo que no cabe se tira, como en Paula: el reproductor deja de leer paquetes antes) */
static void audio_mete(mr_audio *a, const short *pcm, uint32_t n)
{
    uint32_t libre = a->cabe - (a->entra - a->sale), p = a->entra % a->cabe, i;
    if (n > libre) n = libre;
    i = a->cabe - p < n ? a->cabe - p : n;
    memcpy(a->cola + p * a->canales, pcm, i * a->canales * 2);
    if (i < n) memcpy(a->cola, pcm + i * a->canales, (n - i) * a->canales * 2);
    a->entra += n;
}

/* PCM de 16 bits con signo (MintAMP, Helix): de más de dos canales, los dos primeros */
void audio_write_s16(mr_audio *a, const short *pcm, unsigned frames, int channels)
{
    short tmp[1024];
    if (!a || !pcm || channels < 1) return;
    if (channels == a->canales) { audio_mete(a, pcm, frames); return; }
    while (frames) {
        unsigned n = frames > 512 ? 512 : frames, i;
        for (i = 0; i < n; i++, pcm += channels) {
            if (a->canales == 1) tmp[i] = channels >= 2 ? (short)(((int)pcm[0] + pcm[1]) / 2) : pcm[0];
            else { tmp[2 * i] = pcm[0]; tmp[2 * i + 1] = channels >= 2 ? pcm[1] : pcm[0]; }
        }
        audio_mete(a, tmp, n);
        frames -= n;
    }
}

/* PCM del contenedor (WAV, AVI...): 8 bits sin signo o 16 bits con signo, en el orden de la máquina */
void audio_write(mr_audio *a, const unsigned char *pcm, unsigned bytes)
{
    short tmp[1024];
    unsigned i, n;
    if (!a || !pcm) return;
    if (a->bits == 16) { audio_mete(a, (const short *)pcm, bytes / 2u / (unsigned)a->canales); return; }
    for (; (n = bytes > 1024 ? 1024 : bytes - bytes % (unsigned)a->canales) != 0; pcm += n, bytes -= n) {
        for (i = 0; i < n; i++) tmp[i] = audio_pcm_u8_to_s16(pcm[i]);
        audio_mete(a, tmp, n / (unsigned)a->canales);
    }
}

/* (lo atiende el proceso) */
void audio_service(mr_audio *a) { (void)a; }

static uint64_t audio_us(const mr_audio *a, uint32_t n) { return (uint64_t)n * 1000000u / a->rate; }

uint64_t audio_elapsed_us(mr_audio *a)
{
    uint32_t t, resto;
    uint64_t us, pasa;
    if (!a) return 0;
    t = a->tocadas;
    us = ahora_us();
    if (t != a->vistas || !a->cuando_us) {
        a->base_us += audio_us(a, t - a->vistas);
        a->vistas = t;
        a->cuando_us = us;
    }
    resto = a->dadas - t;                           /* lo que tiene AHI: el reloj no pasa del trozo que suena */
    if (resto > a->trozo) resto = a->trozo;
    pasa = us - a->cuando_us;
    if (pasa > audio_us(a, resto)) pasa = audio_us(a, resto);
    return a->base_us + pasa;
}

unsigned long audio_elapsed_ms(mr_audio *a) { return (unsigned long)(audio_elapsed_us(a) / 1000u); }

unsigned long audio_buffered_ms(mr_audio *a)
{
    return a ? (unsigned long)(audio_us(a, a->entra - a->sale + (a->dadas - a->tocadas)) / 1000u) : 0;
}

int audio_starved(mr_audio *a) { return !a || (a->entra == a->sale && a->dadas == a->tocadas); }

unsigned long audio_capacity_ms(mr_audio *a) { (void)a; return COLA_MS; }

int audio_active_requests(mr_audio *a) { return a && a->dadas != a->tocadas; }

void audio_diagnostics(mr_audio *a, mr_audio_diagnostics *diag)
{
    if (!diag) return;
    memset(diag, 0, sizeof *diag);
    if (!a) return;
    diag->audio_clock_us = audio_elapsed_us(a);
    diag->fifo_buffered_ms = (unsigned long)(audio_us(a, a->entra - a->sale) / 1000u);
    diag->total_buffered_ms = audio_buffered_ms(a);
}

void audio_set_running(mr_audio *a, int on) { if (a) a->sonando = on != 0; }

void audio_set_volume(mr_audio *a, int v) { if (a) a->volumen = v < 0 ? 0 : v > 64 ? 64 : v; }

/* Tira lo que hay en cola; lo que ya tiene AHI suena, y el reloj sigue donde estaba */
void audio_flush(mr_audio *a)
{
    if (!a) return;
    Forbid();
    a->sale = a->entra;
    Permit();
}

void audio_close(mr_audio *a)
{
    if (!a) return;
    a->fin = 1;
    while (a->estado) Delay(1);
    audio_suelta(a);
}

void audio_set_timing_mode(int on) { (void)on; }
