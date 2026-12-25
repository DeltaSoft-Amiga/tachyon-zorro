/* What Tachyon's C libraries expect from the runtime of the direct compiler (dashc) and the C route (./dash --gcc)
   does not have. Only for tools/build_gcc.sh. */

/* The diagnostic of third_party/mintvid/dashweb_video.c looks at the first bytes of _dash_quit to hook the exit of the
   program; here it does not find what it expects, says so in the trace and hooks nothing. Nobody calls these two. */
void _dash_quit(int code) { (void)code; }
void _dash_finish(void) { }

/* The ctype table that newlib's headers read through a function (gcc without -noixemul's own) */
#define U 1
#define L 2
#define N 4
#define S 8
#define P 16
#define C 32
#define X 64
#define B 128
static const unsigned char tab[1 + 256] = { 0,
    C, C, C, C, C, C, C, C, C, C|S, C|S, C|S, C|S, C|S, C, C, C, C, C, C, C, C, C, C, C, C, C, C, C, C, C, C,
    S|B, P, P, P, P, P, P, P, P, P, P, P, P, P, P, P, N|X, N|X, N|X, N|X, N|X, N|X, N|X, N|X, N|X, N|X, P, P, P, P, P, P,
    P, U|X, U|X, U|X, U|X, U|X, U|X, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, P, P, P, P, P,
    P, L|X, L|X, L|X, L|X, L|X, L|X, L, L, L, L, L, L, L, L, L, L, L, L, L, L, L, L, L, L, L, L, P, P, P, P, C };
const char *__locale_ctype_ptr(void) { return (const char *)tab; }
