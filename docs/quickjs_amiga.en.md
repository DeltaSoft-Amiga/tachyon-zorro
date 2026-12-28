# QuickJS on AmigaOS 3.x

*English | [Castellano](quickjs_amiga.md)*

Measured on 2026-10-15 in FS-UAE (A1200, Kickstart 3.1, 8 MB of Fast RAM). First tests from an earlier
research session; the scripts are now in `tools/`.

## Why QuickJS

| Engine | JavaScript | License | For us |
|---|---|---|---|
| QuickJS (Bellard) | ES2023+ (its website says ES2025) | MIT | The one we chose. Works on big-endian. |
| quickjs-ng | ES2023+ | MIT | Alternative; its big-endian support was removed once and then restored. |
| XS (Moddable) | almost the whole standard | LGPL3 | Plan B: very little RAM, big-endian option. |
| Duktape | ES5.1 | MIT | The one in NetSurf 68k. Stalled since 2022. Falls short. |
| V8, SpiderMonkey, JSC | everything | various | No 68k version, and huge. |

## Changes for AmigaOS

In `third_party/quickjs/quickjs.c` (second commit of the repo, to see the diff):

1. `malloc_usable_size`: libnix doesn't have it. Each block is preceded by an 8-byte header holding its size
   (`amiga_malloc`, `amiga_free`, `amiga_realloc`), so `malloc_size`, and with it `JS_SetMemoryLimit`, count the
   real memory (returning 0, like the old Emscripten branch did, counted nothing).
2. `tm_gmtoff`: libnix doesn't have it; the Windows path (`gmtime`/`localtime`) is used.
3. No `CONFIG_ATOMICS`: `Atomics` needs threads.
4. Sampling profiler, only when built with `-DJS_PERFIL` (task 37a3): `JS_PerfilMuestra(rt)` records the
   function at the top of the stack (bytecode or native) and the ones below it; lib/js.dash calls it 50 times per
   second from a VBlank interrupt, and `JS_PerfilVolcar(ctx, n)` writes out the heaviest ones (self and total,
   file:line:column of the start of the function). Usage:
   `tools/build_qjs.sh lib -DJS_PERFIL` and `DASH_CFLAGS=-DJS_PERFIL tools/medir_visor.py ...` (dashweb writes it
   out when the page's scripts finish; also the seconds by how often each function repeats, and what is
   interpreting, properties and memory: docs/JIT_PLAN.md, J0b); then `tools/build_qjs.sh lib` to go back to the normal build. Without the
   macro, the code isn't even compiled.

5. `JS_SetInterruptCatchable(rt, 1)` (task 42e): the next "interrupted" from the interrupt handler can be
   caught, so the catch and finally blocks of the interrupted script run (without this change, QuickJS marks it as
   uncatchable and skips the finally blocks: Preact's signals library on xataka.com was left with a half-updated
   computed, and from then on every click gave "Cycle detected"). lib/js.dash uses it for the first cut-off at 30 s;
   if the script keeps running for 5 more seconds, the cut-off can no longer be caught.
6. `find_var` with an index by name (task 38c7): it looked for each variable among all those of its function, and
   resolving a name looks for it in its function and in all those around it. A minified script puts thousands of
   variables in one function: YouTube's main one (10.8 MB) took 138 s to compile in the emulated 68040, 56 % of it in
   `find_var` (gprof on the PC). With 32 variables or more, the function gets a hash table (`vars_htab`, open
   addressing; no variable is ever removed, so those with one name are all in the run that starts at its hash).
   Compiling it: 66 s (on the PC, from 1.03 to 0.49 s); the bytecode comes out identical. Measured with
   `tests/bench/js_grande.dash`.
7. `isnan`, `isinf` and `isfinite` from the double's bits (`amiga/math.h`, task 38c3): FS-UAE's emulated FPU
   compares infinities wrongly (`fcmp` of Infinity with Infinity gives "unordered": `inf == inf` is false and
   `isnan(inf)` true, also with `__builtin_isnan`; GCC emits a correct `fcmp` and `fseq`). QuickJS took Infinity as 0
   when making it an integer (`JS_ToInt32Sat`): `[].flat(Infinity)` failed (YouTube's player was left without its
   methods), and so did `slice(0, Infinity)`, `substring`, `at`, `fill`, `charAt`, `copyWithin` and
   `isNaN(Infinity)`. Direct comparisons (`Infinity === Infinity`) are still up to the FPU: false in the emulator.

`third_party/quickjs/amiga/fenv.h` is empty: libnix's one doesn't compile and QuickJS uses nothing from it.
`third_party/quickjs/amiga/qjsamiga.c` is a test launcher: it runs the given `.js` files and measures time
(EClock from `timer.device`) and memory. It asks for 256 KB of stack.

8. `JS_NAN_DOUBLE` (`cutils.h`, task 41c): the m68k-amigaos gcc emits a NaN constant (`NAN`, `__builtin_nan`) as
   `fmove.s #0x7f800000`, which is Infinity; `new Date(NaN).getTime()` returned Infinity. The NaNs QuickJS produces at
   run time now come from a `volatile` double in memory. Data tables with `NAN` are fine. Pending:
   `setMilliseconds(NaN)` leaves the date at 1970.

9. `js_deq` (`quickjs.c`, task 41d): for the same reason as 7, `Infinity === Infinity` was false in the emulator;
   equality and `<=`/`>=` of two doubles compare the bits when both are infinite. WPT's testharness.js tells 0 from
   -0 with `1/x === 1/y`, and every comparison with 0 failed ("expected 0 but got 0").
10. `f64_a_i64` (`quickjs.c`, task 76): `get_date_fields` and `set_date_fields` converted the time value from
   `double` to `int64_t` with libgcc's `__fixdfdi` as linked by dashc's runtime, which on the 68k comes out 2^32 too
   high when bit 31 of the result is set: `new Date(1709164800000)` was 18 April 2024 instead of 29 February, and
   about half of all days came out 49 days late (when turning `Date.now()` into text, for instance). `f64_a_i64`
   converts in 16-bit pieces. The bug is in the runtime (reported to Dash on 2026-11-18); any other
   `(int64_t)double` in C linked by dashc has it too.
11. `JS_SetModuleAskFunc` (`quickjs.h`, `quickjs.c`; 2026-12-26): before loading the first of the modules another one imports,
    QuickJS gives the name of every one still missing (`js_module_ask`), and also when `import()` is called. That way they are
    requested at the same time (`jsdom_modulo_pedir`, lib/jsdom.dash); the loader is the same as before, one by one, each
    waiting for its own. Without the function set, nothing changes.
12. Faster compilation (`js_salto.h`, `quickjs.c`; 2026-12-27). The resulting bytecode is the same, byte for byte.
    - To know whether a `(` starts an arrow function, the parser read up to its `)` and went back, so nested parentheses were
      read many times over. `js_pz_buscar` goes through the text once, remembers where each one closes and what it holds, and
      leaves anything unclear to the original code.
    - `get_line_col_cached` keeps a mark every 512 bytes instead of counting from the last position.
    - Short integers are read without `js_atof`.
13. Functions compiled on their first call (`js_perezosa.h`; 2026-12-27), with `JS_SetLazyFunctions(rt, bytes)` in scripts of
    that size or more (0, off, is the default; Tachyon asks for 4096). Of a long function, the parameters are read, the body is
    skipped, and its text and the outer variables it names are kept; when called, it is compiled and takes its place. One
    visible difference: a syntax error inside a function is thrown when it is called, not when the script is read.
    - Compiled at once: those under 200 bytes, those called right away, and those with `eval`, a `with` around them, `super` or
      private names from outside, or characters the scanner does not know.
    - `TACHYON_JS_ENTERO` (environment variable) turns it off, to compare.
14. Regular expressions (`libregexp.c`, `libregexp-opcode.h`, `quickjs.c`; 2026-12-27). A test of our own compared the new
    engine with the previous one on 2.8 million random expressions (13.7 million matches): the answers are the same.
    - The compiler works out how a match can start: a fixed text, a character from a bit table, or the start of the input.
      `exec` then jumps to the first possible place instead of trying every position (`/^x/` on 5 KB: 190 times less on the
      Amiga).
    - Classes (`\w`, `[a-z-]`) on 8-bit strings use a bit table, and a loop over one class (`\s+`) advances in one go, without
      saving a backtrack point per character. Lazy loops (`.*?;`) look for what follows first.
    - The backtrack stack is fixed for ordinary cases and the captures live on the C stack: running one allocates nothing.
    - `new RegExp` with a source and flags seen before comes from a 32-entry cache.
    - `test`, `exec`, `match`, `replace`, `search` and `split` loop in C, without building the intermediate results, as long as
      nobody has touched `RegExp.prototype` or the expression (`js_re_normal`). Otherwise, the path of the standard.
15. Strings (`quickjs.c`; 2026-12-27):
    - those of one Latin-1 character are ready-made (`rt->una_letra`): `s[i]`, `charAt`, `split('')` and iterating create nothing;
    - `s += x` grows in place, with a quarter to spare, if nobody else holds the string; templates measure and copy once;
    - `indexOf`, `includes`, `split` and `replace` with a string search by its first two letters (`string_indexof`);
    - `toLowerCase` and `toUpperCase` do not copy when nothing changes; neither does `replace`;
    - `JSON.stringify` copies runs with nothing to escape in one go, and `JSON.parse` adds properties without looking them up;
    - comparing strings (`js_string_eq`) looks at the first and last characters first, and two different interned names (atoms) are
      not compared character by character; `===` and `== null` between strings, objects and `undefined` neither copy the values nor
      go through the general comparison. 10 to 15 % less in loops that compare;
    - calling a C function does not go through `JS_CallInternal`, and the methods and `length` of a string are read without
      leaving the interpreter.

    Measured with `tests/bench/textos.js`; kept by `test_js_regex` and `test_js_textos`.
16. The text of a script, once (`JSTexto`; 2026-12-27). Each function kept a copy of its piece for `toString()` and to be
    compiled when called, and the ones inside it, another. Now they all point into the same reference-counted text.
    - When compiled code is written the text goes apart: `JS_WRITE_OBJ_NO_TEXT` leaves it out and the reader supplies it
      (`JS_ReadObjectText`). The 57 scripts of five pages take 2.3 MB instead of 16.3.
    - `JS_WriteCompiled` also writes the lazy functions already compiled; `JS_LazyCompiled` tells how many bytes that is.
      `BC_VERSION` is 7.
    - The disk cache (`src_c/tachyon.c`, `_jsc_*`) saves that: one file per script (`xxxxxxxx.bc`, the hash of its text; at most
      512 files and 32 MB), after 2 s without compiling or when the page goes. If the page then compiles quite a lot more, it is
      saved again. Kept by `test_js_cache`.
17. Contexts for frames, and copies between contexts (2026-12-27).
    - `JS_NewContextShared(ctx)`: a context with its own global object, which inherits from the one of `ctx`, and its own `eval`;
      `Object`, `Array` and the prototypes are the same ones. An `<iframe>` runs its scripts there, and its `var`s and functions
      stay in its window. They used to run inside `new Function` with a `with` and a Proxy: no cache, no lazy functions.
    - `JS_CloneCompiled(ctx, from, obj, func)`: what one context compiled, for another one of the same runtime. A script loaded by
      the page, two frames and a Worker is compiled once.
    - Kept by `test_jsdom_marco_contexto`.
18. `JS_AbandonRuntime` (2026-12-27): for whoever keeps all the memory of the runtime in a pool. From the first call on no value is
    freed; the second one runs the finalizers of the embedder's classes, and the pool can go. With `_JS_GUARDAS` or `JS_PERFIL`
    everything is freed as before.

11. Compiling scripts faster (`quickjs.c`, `cutils.c`, 2026-12-26). YouTube's 9.8 MB one: from 7.5 to 4.5 s on the emulated
    68040; the bytecode is identical, also for 6000 other `.js` files. Test: `test_js_compilar`.
    - `js_parse_skip_parens_token`: to know whether a parenthesis belongs to an arrow function (or a bracket to a
      destructuring) all of it was parsed, and again for each one inside. Now `js_skip_arrow_args` nearly always answers
      from the first letters, and one pass keeps what it finds out about the inner ones (`JSSkipEntry`).
    - `resolve_labels`: each jump made shorter moved all the code after it and went over all labels, jumps and lines. Now
      the cuts are noted (`JumpCut`) and everything moves once.
    - `js_parse_expr_binary`: one loop by precedence instead of eight calls per expression.
    - `parse_ident` looks ASCII names up in the source itself, and `js_parse_string` copies text without escapes at once.
    - `get_line_col` counts four bytes at a time; tables and `DynBuf`s do not grow from 1; and the last empty block of each
      size of `js_malloc` is not given back (it was asked for and freed over and over).
12. Making functions faster (`quickjs.c`, 2026-12-26). A big script defines thousands when it starts, and each one got its
    `length`, `name` and `prototype` one by one, going through three shapes (`JSShape`). Now the context keeps the final
    shape of the normal ones (`func_shape`, like `array_shape` for arrays) and `js_closure` makes the function with it from
    the start; giving it another name only changes the value (`js_function_replace_name`). Test: `test_js_funciones`.
13. `JS_CompilePoll` (2026-12-26): called every 32 functions while a script is compiled, for the window (below).

### The window while a script runs

A script used to hold the whole browser until it ended: YouTube's main one, 2.5-2.9 s on the emulated 68040, its video
too. Now the interrupt handler (`_js_interrumpir`), `JS_CompilePoll` and the style of the page (`ceder_ventana`,
`lib/ceder.dash`) call `dw_mientras_js` (`src/dashweb.dash`, through `src_c/bombeo.c`) every 40 ms, once the script has
run for 100 ms. It scrolls, paints, lets the window change size and shows the next pictures of the video. It never calls
the JavaScript nor touches the DOM or the layout. Clicks, keys and buttons wait in `dw_retenidos` until the script ends.
With 420 KB of stack or less left, or in another process, it does nothing. The longest time without looking at the
window during that script is now 0.54-0.57 s; the script takes 4.6-5.1 s, as the video has its share of the CPU.
The trace (`TRAZA`) says how many times the window was looked at and the longest gap.

Opening a page has the same: reading its style sheets (`css_leer`), indexing them (`_estilo_indexar`) and the steps
between the scripts and the first layout (`ceder_ventana_ya`). YouTube's sheet is 3.8 MB; the window was not looked at
for 1.7-1.85 s there, and now for 0.34-0.42 s. The same between the steps of each restyle and layout that a script asks
for (`_documento_al_dia`): 0.5-0.7 s while YouTube's player was being set up, now less than 0.15 s.

A text that JavaScript gives to an exported Dash function carries no length: `t.length` and `str_code(t, i)` count it
all again each time. Do not walk one letter by letter in Dash. Checking that what goes to localStorage has no line
breaks did, and froze YouTube once for 2.7 s and three times for 0.4 s; it is now `js_sin_control`, in C.

A connection opens in the network task, but its request leaves only when `http_avanzar` is called. During a long script
nobody called it: `dw_mientras_js` now calls `http_enviar_abiertas`, which sends the requests of those already open (what
arrives is still delivered later). And a round of page timers longer than 1 s (`JS_LOTE_MS`) goes on in the next turn of
the main loop, between two timers. A single timer is never split: YouTube has one of 15-20 s.

## Problems found

- The ROM's double-precision maths libraries (`mathieeedoubbas`, the ones libnix's `-lm` uses) give
  wrong results: `0.1 + 0.2` came out as `0.3`, and `sort` and JSON gave different output. With GCC's
  `fp-bit` (the one in Dash's `runtime/softfloat`) or with an FPU they come out right. `Math.sin` and `Math.pow` are
  still off in the last digit: a libm written in C would be needed (fdlibm, the one V8 uses).
- `build_qjs.sh` uses Dash's GCC options: bebbo's optimizer with its `e` and `r` passes produced
  wrong code in Dash.
- FS-UAE's JIT (3.2.35) does not note that the FPU has been used (`regs.fpu_state`, set only by its interpreter). While a
  process has run no FPU instruction in the interpreter yet, `FSAVE` gives an empty frame, exec does not save FP0-FP7
  when it switches tasks, and they come back as NaN. Compiling a script in its own process gave "invalid number literal"
  for correct code (34 of 225 tries; with `uae_compfpu=false`, 0 of 215), and it was compiled again in the program.
  `_js_fpu_en_uso` (`src_c/tachyon.c`) reads `FPSR` at the start, which the JIT does not translate: 0 of 429.

## Size and speed

Executable: about 820-860 KB. A freshly created engine uses 160 KB of RAM; about 290 KB after the benchmarks.

A1200 (68020 at 14 MHz, real speed), in milliseconds:

| Test | 68000 + fp-bit | 68020 + 68882 FPU | PC (reference) |
|---|---|---|---|
| Create the engine | 331 | 320 | – |
| `fib(20)` | 4,286 | 3,876 | 0.4 |
| 100k integer loop | 10,644 | 9,516 | 0.9 |
| 20k decimal numbers | 12,421 | 2,753 | 0.2 |
| `Math.sin` 5k | 9,644 | 1,447 | 0.2 |
| 5,000 objects | 7,724 | 7,187 | 0.6 |
| Sort 5,000 numbers | 20,809 | 16,026 | 1.2 |
| 11 KB JSON (×6) | 9,099 | 7,543 | 0.6 |
| Map with 5,000 keys | 11,505 | 10,317 | 0.8 |
| Compile 57 KB of JS | 22,859 | 21,157 | 2.0 |

With A1200 models fitted with a Blizzard card (in seconds): compiling jQuery 29.2 (020/14), 17.8 (030/50),
8.9 (040/40 and 060/50). The 040 and the 060 give exactly the same result: FS-UAE doesn't emulate their speed
accurately, so the 040/060 have to be measured on real hardware (or a PiStorm).

## As a library (task 15)

`tools/build_qjs.sh lib` produces `build/qjs-lib/libqjs.a` (QuickJS, fdlibm from `third_party/fdlibm` and Dash's
fp-bit) with `quickjs.h` next to it. `lib/js.dash` links it with `@link` and asks for 256 KB of stack with `@stack`.
`Math.*` now gives fdlibm's digits on a PC (`Math.exp(1)` = 2.7182818284590455, like fdlibm; V8 gives
2.718281828459045). Minimal executable with the engine: 889 KB. Creating the engine: 429 ms on the A1200, 7 ms on the
target (68040 + JIT); `fib(20)`: 5.95 s and 59 ms.

When a Dash program that used QuickJS exited, it hung: Dash left `DOSBase` (libnix's variable) set to
NULL and libnix's stdio cleanup used it afterwards (fixed in Dash, D25).

## Next

- Engine memory in exec pools (as Dash does) instead of libnix's `malloc`.
- An FPU variant of `libqjs.a` for programs built with `--fpu`.
- `fib(20)` takes longer when linked into Dash (5.95 s) than in the test launcher (4.3 s): find out why.
- Why each interpreter instruction costs ~125 cycles on the 020 (64-bit values, 256-byte cache).
