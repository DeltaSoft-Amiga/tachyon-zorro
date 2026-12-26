/* El sonido de MintVID en PowerPC, por hacer (con ahi.device; plan en docs/PPC_LOOP.md): audio_open dice que no hay
   sonido, y el vídeo va con su propio reloj, como en un equipo sin tarjeta */
#include <stddef.h>
#include <string.h>
#include "mr_audio.h"
mr_audio *audio_open(unsigned rate, int channels, int bits) { return NULL; }
void audio_write_s16(mr_audio *a, const short *pcm, unsigned frames, int channels) { }
void audio_write(mr_audio *a, const unsigned char *pcm, unsigned bytes) { }
void audio_service(mr_audio *a) { }
uint64_t audio_elapsed_us(mr_audio *a) { return 0; }
unsigned long audio_elapsed_ms(mr_audio *a) { return 0; }
int audio_starved(mr_audio *a) { return 1; }
unsigned long audio_buffered_ms(mr_audio *a) { return 0; }
unsigned long audio_capacity_ms(mr_audio *a) { return 0; }
void audio_diagnostics(mr_audio *a, mr_audio_diagnostics *diag) { if (diag) memset(diag, 0, sizeof *diag); }
int audio_active_requests(mr_audio *a) { return 0; }
void audio_set_running(mr_audio *a, int on) { }
void audio_set_volume(mr_audio *a, int v) { }
void audio_flush(mr_audio *a) { }
void audio_close(mr_audio *a) { }
void audio_set_timing_mode(int on) { }
