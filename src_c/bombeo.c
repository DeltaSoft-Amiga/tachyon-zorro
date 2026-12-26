/* The window stays alive while a long script of the page runs: QuickJS asks _js_interrumpir (tachyon.c) every few
   thousand operations, and from there, every 40 ms, dw_mientras_js (src/dashweb.dash) looks at the window: it scrolls,
   paints and shows the video. On its own, not in tachyon.c: only the browser has that @export, and the linker takes this
   file from libpegamento.a only for the program that calls js_bombeo */
#include <exec/types.h>
#include <exec/tasks.h>
#include <proto/exec.h>

void dw_mientras_js(void);
extern void (*_js_bombeo)(void);
extern void (*JS_CompilePoll)(void);         /* quickjs.h */
extern struct Task *_js_bombeo_tarea;
void _js_bombear_compilando(void);

void js_bombeo(LONG si)
{
    _js_bombeo_tarea = FindTask(NULL);
    _js_bombeo = si ? dw_mientras_js : 0;
    JS_CompilePoll = si ? _js_bombear_compilando : 0;
}
