# Language and library coverage

Status of `v32cc` against C89, C99, C11 and C23 (audit of 2026-11-04, compiler `20261102-dev` plus the changes
made during the audit). The short answer: **v32cc is a freestanding-first C compiler for a machine that is not
a conventional C target. C89 and most of C99's syntax are covered; it does not claim conformance to any ISO C
edition**, and `__STDC_VERSION__` stays `199901L`. This file says exactly where it deviates.

| Edition | Syntax | Library | Blocking deviations (cannot be closed cheaply) |
|---|---|---|---|
| C89/C90 | complete (all probes compile) | complete, hosted | bit-field widths not enforced; `DBL_DIG` is 6 (needs 10); `true`/`false`/`bool` always reserved |
| C99 | all but VLAs and `_Complex` | all but `<complex.h>`, `<tgmath.h>`, wide I/O, `wcsto*` | `long long` is 32 bits by default (64 with `--long-long=64`, see [LONGLONG.md](LONGLONG.md)); `double` is binary32; no VLAs; no `_Complex` |
| C11 | all but `_Thread_local` semantics and `<threads.h>` | no `<threads.h>`, no Annex K | same as C99 |
| C23 | about three quarters of the probes | no `<stdbit.h>`, no `<stdckdint.h>` | same, plus `_BitInt`, `_Decimal*`, keyword forms `alignas`/`thread_local`/`static_assert` |

`tests/coverage.py` holds ~150 one-line probes. `make check` runs it against `tests/coverage_expect.json`, so a
construct that starts or stops compiling fails the build until this file is updated. Probes only show that a construct is
**accepted**; run-time behaviour is covered by `tests/c`. The full probe table is at the end.

## The machine model (why "conformance" is the wrong word)

Everything is one 32-bit word: `sizeof` of every scalar and pointer is 1, `CHAR_BIT` is 32. That is a legal C
implementation as far as sizes go. The real deviations from the standards:

* **`long long` is 32 bits by default.** C99 and later require at least 64. Every use warns (`-Wlong-long`), but `int64_t`,
  `uint64_t`, `intmax_t` and `uintmax_t` are silent 32-bit typedefs, so portable code using them compiles and misbehaves.
  Since `20261213-dev`, `--long-long=64` makes `long long` (and those typedefs, `strtoll`, `%lld`...) two words, with every
  operation a call to a run-time helper ([LONGLONG.md](LONGLONG.md)). With it, the integer side of C99 is met; the
  other deviations listed here remain, which is why the option is not called `-std=c99`.
* **`double` and `long double` are binary32**, the same as `float`; `DBL_DIG` is 6 where C89 onwards need 10. `__STDC_IEC_559__` is not defined.
* **Narrow types and `limits.h`.** Every type takes one word and `CHAR_BIT` is 32. Plain `char` never wraps, so
  `CHAR_MIN`/`CHAR_MAX` are the `int` range. `short`, `unsigned short`, `signed char` and `unsigned char` (and
  `int8_t`..`uint16_t`) wrap at 16 or 8 bits (`short s = 70000` gives 4464), and `limits.h` gives them their 8/16-bit
  limits (`SCHAR_MIN` -128, `SCHAR_MAX` 127, `UCHAR_MAX` 255, `SHRT_MIN` -32768, `SHRT_MAX` 32767, `USHRT_MAX` 65535),
  matching `stdint.h` and the code that masks, sizes tables or loops with them. Departures from ISO C, unavoidable on
  this word-addressed target: `UCHAR_MAX` is not `2^CHAR_BIT - 1`, and `CHAR_MAX` is neither `SCHAR_MAX` nor `UCHAR_MAX`.
* **Bit-field widths are not enforced** (`-Wbitfield`): `unsigned a:3 = 9` reads back 9, not 1.
* **`NULL` is -1 by default** (stock Vircon32 compatibility; `--null 0`, and `--hosted`, give 0). `nullptr` follows the configured value.
* **`true`, `false` and `bool` are always defined/reserved**, even without `<stdbool.h>`, so the common C89 idiom
  `enum { false, true }` or `typedef int bool;` does not compile.
* Preprocessor `#if` arithmetic is 64-bit, while `intmax_t` is 32-bit.
* `__STDC_NO_COMPLEX__`, `__STDC_NO_VLA__` and `__STDC_NO_THREADS__` are defined; `__STDC_HOSTED__` follows `--hosted`.
* Not supported at all: VLAs, `_Complex`/`<complex.h>`, `_BitInt`, `_Decimal*`, `__int128`, computed goto, nested
  functions, GNU extended `asm`, `alloca` (see NOTES: the outgoing-argument area sits at SP), wide-character stdio.

## A struct tag as a type name

In C a tag (`struct P`, `union U`, `enum E`) names a type only after its keyword. v32cc also accepts the tag alone, as C++ and the
stock compiler do (`struct P{int x;}; P p;`), in every mode. The reason is the stock headers, which ship unmodified and use tags
alone: `date_info` and `time_info` in `time.h`, `malloc_block` in `misc.h` (and the prototypes of `translate_date` and `translate_time`
take `date_info*` / `time_info*`). The exact rule:

* A name that is not a typedef, variable, function or enumerator in scope but is a tag in scope is a type name. A typedef or a
  variable of the same name hides the tag (`int P = 3;` after `struct P {...};` is a variable).
* Warning kind `tag-as-type` (off by default, on with `-Wall` / `-Wextra`; listed by `--list-warnings`) reports each such use in
  user code, naming the tag and `struct P` as the way to write it. It is never reported for a file under the compiler's own include
  directories (the stock headers), nor in the stock dialect (`--stock-mode`, v32cc run as `compile`), where it is the dialect.
  Code that uses a stock header's type alone (`date_info d;` in your own file) does get the warning under `-Wall`; write `struct date_info d;`.
* `-Werror=tag-as-type` makes it an error; nothing stricter exists (there is no option that rejects it).

## Notes on the stock headers

The stock headers (`inc/vircon32/`) are shipped unmodified, by policy. Known problems in them are documented, not patched:

* **`time.h` `translate_date` and years divisible by 400.** It computes `is_leap_year = (year % 4 == 0) && (year % 100 != 0)`, so 2000
  (and 2400, ...) is taken as a common year. Checked on the console (`v32orun`, the header unmodified): for year 2000, day index 59 gives
  1 March instead of 29 February, and day index 365 gives "December 32". The correct rule is `(y % 4 == 0 && y % 100 != 0) || y % 400 == 0`.
  Workaround, in your own code (it re-runs the header's function with 2004, which it treats as leap, and keeps the year; verified the same way):

```c
void translate_date_fixed( int date, date_info* d )
{
    int year = date >> 16;
    translate_date( date, d );
    if( year % 400 == 0 && (date & 0xFFFF) >= 59 )
    {
        translate_date( (2004 << 16) | (date & 0xFFFF), d );
        d->year = year;
    }
}
```

  The man page vircon32-time(3) (LIMITATIONS) says the same.

## What each edition still needs

Effort is a rough estimate of work in this code base (S: a day, M: a few days, L: weeks).

### Cheap (S) and worthwhile
* `unreachable()` in `<stddef.h>`, C23 `f(...)` with no named parameter (and one-argument `va_start`), `<stdbit.h>` and `<stdckdint.h>`
  (need only a few `__builtin_*_overflow`/`clz`/`ctz`/`popcount` builtins, also commonly used by GNU code), `__builtin_bswap*`, `__builtin_abs`, `__builtin_memcpy` family.
* `<tgmath.h>` (possible now that `_Generic` exists; `float`, `double` and `long double` share a format, so it maps onto the plain functions).
* `alignas`, `alignof`, `static_assert`, `thread_local` as keywords in C23 mode (requires a `-std=` option).

### Medium (M)
* **A `-std=` option** (`c89`, `c99`, `c11`, `c17`, `c23`, `gnu*`): sets `__STDC_VERSION__`, switches `bool`/`true`/`false`,
  `restrict`, `inline`, `typeof`, `asm` and the C23 keywords between identifier and keyword, so old C89 code that uses those
  as names compiles. This is the single most useful change for running other people's C89/C99 sources.
* **Bit-field width enforcement** (mask on store, sign-extend on load). Required by every edition.
* **VLAs** (`__STDC_NO_VLA__` becomes 0). Blocked by the code generator's layout: outgoing arguments live at `[SP, SP+max_out)`
  and `max_out` is only known at the end of a function, so moving SP mid-expression corrupts them. Fix: address locals and
  arguments off a frame pointer, or compute `max_out` in a pre-pass. `alloca` falls out of the same change.
* Computed goto (`&&label`, `goto *p`): the CPU has an indirect jump.
* `<threads.h>` mapped onto the existing `<pthread.h>` layer, for v32nix only.

### Large (L) — decide whether they are goals
* **Real 64-bit `long long`**: done as an option, `--long-long=64` (`20261213-dev`, [LONGLONG.md](LONGLONG.md)). Left:
  `switch` on `long long`, `long long` bit-fields, address initializers of `long long` globals, and making it the default.
* **64-bit `double`**: soft-float (the CPU only has binary32) plus a rewritten `libm`, `printf` and `strtod`. Without it
  the floating-point requirements of every edition stay violated (as on other targets with a 32-bit `double`; document it, as here).
* `_Complex`, `_BitInt`, `_Decimal*`: low value for this target. Keep the `__STDC_NO_*` macros.

## Decisions needed before an official release

1. **`__STDC_VERSION__`.** Syntax now covers most of C11, so many programs test for `>= 201112L` to enable `_Generic`/`_Static_assert`. Raising it is a
   claim; leaving it at `199901L` hides working features. A `-std=` option (above) resolves this.
2. **Silent 64-bit typedefs.** At minimum make `int64_t`/`uint64_t`/`intmax_t` warn like `long long` does by default (with `--long-long=64` they are 64 bits).
3. **`true`/`false`/`bool` always reserved** (C89 compatibility), via `-std=`.

## Added during the audit

Language: `_Generic`, `__builtin_types_compatible_p`, `typeof`/`__typeof__`/`typeof_unqual`, `_Alignas` (parsed, ignored),
`_Atomic(T)`, `[[standard attributes]]` and `[[gnu::...]]`, `__has_c_attribute`, `_Static_assert` without message,
`nullptr`, `constexpr` (integers fold; other types are plain `const`), digit separators, `u8`/`u`/`U` literals,
`enum E : type`, `__VA_OPT__` (basic), `_Pragma`, labels before declarations, `__builtin_va_list`, `__has_include`; preprocessor fixes
for `# ## #` pasting and unsigned `#if` arithmetic. New headers `stdalign.h`, `stdnoreturn.h`, `iso646.h`, `uchar.h`.
Library: the missing C99 `<math.h>` functions (with `f` and `l` forms and the classification macros), `llabs`, `lldiv`,
`mblen` family, `strtold`, `aligned_alloc`, `quick_exit`, `strxfrm`, `freopen`, `timespec_get`, `<inttypes.h>` functions and macros, the
C99 `<float.h>` names, and `<wchar.h>`, `<wctype.h>`, `<fenv.h>` (a stub: round-to-nearest only, no exception flags).
Several existing `libm` functions were inaccurate (`cos` and `tan` errors in the hundred-thousand-ulp range) and were rewritten; see CHANGES.md.

## Probe table (generated by `tests/coverage.py --markdown`)

### C89

| construct | result | first error |
|---|---|---|
| basic types/ops | yes |  |
| struct/union/enum | yes |  |
| bitfields | yes |  |
| function pointers | yes |  |
| K&R function defn | yes |  |
| switch/goto/labels | yes |  |
| string literal concat | yes |  |
| multi-dim arrays/init | yes |  |
| sizeof/casts/comma/ternary | yes |  |
| typedef, static, extern, register | yes |  |
| const/volatile | yes |  |
| varargs (stdarg) | yes |  |
| trigraphs | yes |  |
| octal/hex/suffix literals | yes |  |
| wide char/string (L'') | yes |  |
| function-like macros, # ##  | yes |  |
| #if/#elif/defined | yes |  |
| implicit int (function without a return type) | yes |  |
| float ops / double arithmetic | yes |  |
| pointer arith / arrays of ptrs | yes |  |
| struct by value, assign, return | yes |  |
| long double | yes |  |
| long (32-bit expected?) vs int semantic | yes |  |
| signed char/short wrap | yes |  |

### C99

| construct | result | first error |
|---|---|---|
| // comments | yes |  |
| mixed decl/code, for-decl | yes |  |
| long long | **no** | 1:21: error: 'long long' is a 32-bit word on Vircon32 [-Werror=long-long] |
| long long printing/64-bit width | **no** | 1:35: error: 'long long' is a 32-bit word on Vircon32 [-Werror=long-long] |
| _Bool / stdbool | yes |  |
| stdint.h exact widths incl. int64_t | yes |  |
| inttypes.h / PRI macros | yes |  |
| designated init (array/struct) | yes |  |
| compound literals | yes |  |
| VLA | **no** | 1:30: error: not a compile-time constant |
| VLA parameter / [static N] | **no** | 1:26: error: 'n' undeclared |
| flexible array member | yes |  |
| restrict | yes |  |
| inline | yes |  |
| variadic macros | yes |  |
| __func__ | yes |  |
| _Pragma | yes |  |
| hex float literals | yes |  |
| UCN \u escapes | yes |  |
| complex (_Complex) | **no** | 1:32: fatal error: expected ',' |
| <complex.h> | **no** | 1:10: fatal error: cannot open include file "complex.h" |
| <tgmath.h> | **no** | 1:10: fatal error: cannot open include file "tgmath.h" |
| <fenv.h> | yes |  |
| <wchar.h> | yes |  |
| <wctype.h> | yes |  |
| <iso646.h> | yes |  |
| <locale.h> | yes |  |
| <signal.h> | yes |  |
| snprintf/vsnprintf declared | yes |  |
| math C99 (fabsf, lround, isnan, ...) | yes |  |
| struct init: nested designators, mixed | yes |  |
| pointer to VLA / typeof-free sizeof VLA expr | **no** | 1:30: error: not a compile-time constant |
| empty macro args | yes |  |
| for with multiple decl | yes |  |
| label before declaration is error in C99 but ok in C23; mixed decl in switch | yes |  |
| bool in struct bitfield | yes |  |
| long long in switch/case | **no** | 1:21: error: 'long long' is a 32-bit word on Vircon32 [-Werror=long-long] |
| double precision (64-bit double?) | yes |  |
| unsigned long long division | **no** | 1:30: error: 'long long' is a 32-bit word on Vircon32 [-Werror=long-long] |

### C11

| construct | result | first error |
|---|---|---|
| _Static_assert | yes |  |
| _Alignas/_Alignof/stdalign.h | yes |  |
| _Noreturn / stdnoreturn.h | yes |  |
| _Generic | yes |  |
| anonymous struct/union | yes |  |
| _Atomic qualifier/specifier | yes |  |
| <stdatomic.h> | yes |  |
| _Thread_local | yes |  |
| <threads.h> | **no** | 1:10: fatal error: cannot open include file "threads.h" |
| <uchar.h> char16_t/char32_t | yes |  |
| u8/u/U string literals | yes |  |
| u'' U'' literals | yes |  |
| aligned_alloc/quick_exit/at_quick_exit | yes |  |
| __STDC_VERSION__ >= 201112L | **no** | 4:2: fatal error: #error old |
| __STDC_NO_* / __STDC_HOSTED__ | yes |  |
| __STDC__ defined | yes |  |
| _Generic with struct/pointer assoc | yes |  |
| _Static_assert in struct | yes |  |
| _Alignas in struct member | yes |  |

### C23

| construct | result | first error |
|---|---|---|
| true/false/bool keywords (no header) | yes |  |
| nullptr / nullptr_t | yes |  |
| constexpr | yes |  |
| auto type inference | yes |  |
| typeof | yes |  |
| typeof_unqual | yes |  |
| [[attributes]] standard | yes |  |
| [[deprecated]] / [[fallthrough]] / [[noreturn]] | yes |  |
| [[gnu::...]] / __has_c_attribute | yes |  |
| binary literals 0b | yes |  |
| digit separators ' | yes |  |
| #embed | yes |  |
| #elifdef/#elifndef | yes |  |
| #warning | yes |  |
| __has_include | yes |  |
| __VA_OPT__ | yes |  |
| empty initializer {} | yes |  |
| unnamed function params | yes |  |
| (void) omitted: f() means f(void) | yes |  |
| labels at end of block / before decl | yes |  |
| _BitInt | **no** | 1:16: error: implicit declaration of function '_BitInt' [-Werror=implicit-function] |
| enum with fixed underlying type | yes |  |
| typed enum constants > int | yes |  |
| decl after label / attributes on labels | yes |  |
| stdckdint.h ckd_add | **no** | 1:10: fatal error: cannot open include file "stdckdint.h" |
| <stdbit.h> | **no** | 1:10: fatal error: cannot open include file "stdbit.h" |
| memset_explicit / memccpy / strdup / strndup | yes |  |
| u8 char literal u8'a' | yes |  |
| static_assert keyword (no msg) | yes |  |
| thread_local keyword | **no** | 1:1: error: expected a type |
| alignas/alignof keywords (no header) | **no** | 1:9: error: expected a type |
| unreachable() macro | **no** | 2:16: error: implicit declaration of function 'unreachable' [-Werror=implicit-function] |
| one-arg va_start | **no** | /home/claude/v32cc/inc/stdarg.h:9:42: error: va_start in a function that is not variadic o |
| __STDC_VERSION__ >= 202311L | **no** | 4:2: fatal error: #error old |
| bool predefined macros __bool_true_false_are_defined | yes |  |
| char8_t | yes |  |
| _Decimal32 | **no** | 1:16: error: '_Decimal32' undeclared |
| strtol-family 0b parsing (libc) | yes |  |

### GNU

| construct | result | first error |
|---|---|---|
| statement expressions | yes |  |
| case ranges | yes |  |
| ?: elvis | yes |  |
| __builtin_expect/unreachable/clz/popcount | **no** | 1:45: error: implicit declaration of function '__builtin_clz' [-Werror=implicit-function] |
| computed goto | **no** | 1:23: error: expected an expression |
| __attribute__((packed/aligned)) | yes |  |
| zero-length arrays | yes |  |
| asm volatile (GNU) | yes |  |
| nested functions | **no** | 1:28: fatal error: expected ',' |
| __typeof__ | yes |  |
| __int128 | **no** | 1:16: error: '__int128' undeclared |
| __builtin_offsetof / offsetof | yes |  |
| alloca | **no** | 2:23: error: implicit declaration of function '__builtin_alloca' [-Werror=implicit-functio |
| __builtin_va_list etc | yes |  |
| #include_next / #pragma pack | yes |  |
| #pragma once, #pragma GCC diagnostic | yes |  |
| __builtin_choose_expr / types_compatible_p | yes |  |
| # line / __FILE__ / __LINE__ / __DATE__ / __TIME__ | yes |  |
| __COUNTER__ / __INCLUDE_LEVEL__ / __BASE_FILE__ | yes |  |

### C99

| construct | result | first error |
|---|---|---|
| pp: # ## # pastes to ## | yes |  |

### C89

| construct | result | first error |
|---|---|---|
| pp: #if arithmetic is unsigned when an operand is | yes |  |
| pp: #if defined, !, &&, ||, ?: | yes |  |

Totals: C89 26/26, C99 30/40, C11 17/19, C23 29/38, GNU 14/19
