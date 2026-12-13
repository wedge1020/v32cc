# 64-bit `long long`: `--long-long=64` (experimental)

Status: **experimental**, since `20261213-dev`. Off by default: without the option nothing changes (the compiler's output for
every test program is the same as before, byte for byte in bare mode).

C99 requires `long long` to hold at least 64 bits. Vircon32 has 32-bit words and nothing wider, so by default `long long`
is one word, as in the stock compiler, and every use of it warns (`-Wlong-long`). `--long-long=64` makes it two words:

```
v32cc --long-long=64 prog.c -o prog.asm                 # bare console
v32cc --hosted --long-long=64 prog.c -o prog.asm        # with the C library: printf("%lld"), strtoll, ...
```

## Why the option is not called `--std=c99-full`

`long long` is not the only thing between v32cc and C99 (see [CONFORMANCE.md](CONFORMANCE.md)). With 64-bit `long long`
these remain:

* `double` and `long double` are the 32-bit float (C99 does not require IEC 60559 doubles, but `DBL_DIG` must be at least
  10 and here it is 6; `__STDC_IEC_559__` is not defined).
* No variable-length arrays (`__STDC_NO_VLA__`; optional only from C11).
* No `_Complex`, no `<complex.h>` (`__STDC_NO_COMPLEX__`; optional only from C11).
* No `<tgmath.h>`; no wide-character I/O (`fwprintf`, `getwc`...) and no `wcstol` family.
* Bit-field widths are not enforced (a bit-field is a whole word).

So the option names what it does. `-std=` stays reserved for a future switch that selects a language level.

## What changes

| | default (`--long-long=32`) | `--long-long=64` |
|---|---|---|
| `sizeof(long long)`, `sizeof(unsigned long long)` | 1 | 2 |
| `LLONG_MAX`, `ULLONG_MAX` (`<limits.h>`) | 2^31-1, 2^32-1 | 2^63-1, 2^64-1 |
| `int64_t`, `uint64_t`, `intmax_t`, `uintmax_t`, `int_fast64_t`, ... (`<stdint.h>`) | silent 32-bit typedefs | `long long` / `unsigned long long`; `INT64_C()` etc. append `LL` |
| `PRId64`, `SCNu64`, `PRIdMAX`, ... (`<inttypes.h>`) | `"d"`, `"u"` | `"lld"`, `"llu"` |
| constants | 32-bit | C99 rules: a decimal constant that does not fit `int` is `long long`; hex/octal try `unsigned` first; `LL`, `ULL` |
| `-Wlong-long` warning | on every use | off |
| predefined | | `__V32CC_LONG_LONG__` = 64, `__SIZEOF_LONG_LONG__` = 2 |
| hosted library | `libc.v32a` | `libc-ll64.v32a` (also `-std`, `-v32nix`): `printf`/`scanf` `ll`, `j`, `q`; `strtoll`, `strtoull`, `atoll`, `llabs`, `lldiv`, `imaxabs`, `imaxdiv`, `strtoimax`, `strtoumax`, `llrint`, `llround` (and the `f`/`l` forms) work on 64 bits |

A value is two words, the low word first (at the lower address). Everything else stays 32 bits: `int`, `long`, pointers,
`size_t`.

## How it is done

* **Types.** `long long` is an integer type of size 2. A value of it is carried by address, the way the code generator
  already carries structs: assignment copies two words, an argument takes two words of the argument area, a return goes
  through a hidden result buffer.
* **Operations.** The parser lowers every operation on a two-word value to a call of a helper in a small run-time library,
  `libv32ll.v32a` (`rtlib/v32ll.c`, linked in automatically): `__v32ll_add sub mul div mod udiv umod and or xor shl shr sar
  neg not cmp ucmp test`, and the conversions `from_i from_u to_f uto_f from_f ufrom_f`. `long long` to `int` (truncation) is
  inline: it reads the low word. Compound assignment, `++`/`--`, `!`, `&&`, `||`, `?:` and conditions all work.
* **Constants** are folded in 64 bits at compile time. A constant left in a function body is placed in ROM as a two-word
  literal; a global initializer writes both words.
* The helpers use only 32-bit unsigned word arithmetic. Multiplication is done in 16-bit halves; division is a 64-step
  shift-and-subtract with shortcuts for small operands; conversion to and from `float` rounds to nearest even and
  saturates out-of-range values.

## Limits

* **Every file of a program must agree.** Compile and link every file with `--long-long=64`, or none. Objects do not record
  the setting and the linker does not check it: a `long long` passed between files built differently is read wrong.
* **Speed.** Each operation is a function call (tens to a few hundred cycles for `*`, `/`, `%`). Use `int` where 32 bits
  are enough; nothing that does not mention `long long` gets slower.
* `switch` on a `long long` is refused (cast it to `int`, or use `if`/`else`).
* A `long long` bit-field, and a `long long` global initialized with an address, are not supported.
* `long long` and `float` convert through the 32-bit float (`double` is binary32): `(long long)1e15f` is
  999999986991104.
* Not with `--stock-mode` (the stock compiler's `long long` is one word).

## Tests

* `tests/c/t_longlong64.c` (69 checks): constants, arithmetic, division and remainder signs, shifts, comparisons,
  conversions (including `float`), compound assignment, `++`/`--`, arrays, globals, struct members, arguments, returns,
  struct returns, recursion (`fact(20)`), the `<stdint.h>` sizes.
* `tests/c/t_longlong64_hosted.c` (23 checks): `printf`/`scanf` with `%lld %llu %llx %llo %jd`, flags and widths,
  `PRId64`/`SCNd64`, variadic `long long` arguments, `strtoll`/`strtoull` (including overflow and `ERANGE`), `atoll`,
  `lldiv`, `imaxdiv`, `llabs`, `llround`/`llrint`.

The test runner builds a test with `--long-long=64` when its first lines contain `LONG-LONG=64`.
