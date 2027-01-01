# Changes

The dated history of v32cc, newest first. It was kept as "status snapshot" paragraphs in NOTES.md; the paragraphs are moved
here unchanged (square brackets mark a later remark). NOTES.md holds the current status and the to-do list. The version string
(`v32cc --version`, `V32CC_VERSION` in `inc/v32cc.h`) is `20270101-release`. The first release will be cut from the entry below
(`make version VERSION=YYYYMMDD` stamps it).

## 2027-01-01 (version `20270101-release`; release zips)

- **`make release-build`** makes this system's release zip in `build/dist`, from a copy of the sources, and tries it out; **`make release-upload`** puts it
  into the release on GitHub with its checksum. Scripts: `scripts/release-build.sh`, `scripts/release-upload.sh`.
- `make archive` copies this version's release zips from `build/dist` to `../` before it cleans.
- **Fix: the release zips.** The workflow stopped at "expected four C library archives" (there are eight since `--long-long=64`), and left out `libv32ll` and
  `libv32tlsf`, which `--long-long=64` and `--malloc=tlsf` link. Every archive in `bin/lib` is in the zip now, and the zip is tried with both options.
- `scripts/stage_package.sh` lays out the release zip, for the workflow and for `make release-build`.
- Release workflow: the macOS zips are optional. They are made by a job of its own (`make release-build`) that the release does not wait for, and join the
  release when GitHub had a Mac; `with_macos` turns it off. When something else fails, the release is still made, as a draft whose text says what is missing.
- The macOS tests on every push are in a workflow of their own, `ci-macos.yml`.
- Release workflow: a push that changes the workflow while a release is being built no longer makes its last step fail (403).
- Release workflow: the Haiku zip is made on R1/beta6. Haiku took the packages of R1/beta5 off its servers, so nothing could be installed there any more.

## 2026-12-29 (version `20261229-dev`; converted maps)

- **`#tilemap NAME "ground.vmap" WIDTH [HEIGHT]`**: the directive now takes a `.vmap`, the converted map that `tiled2vircon` and
  `MEDIAtoVIRCON` write. The file holds only the tile numbers, so the width in tiles goes after it; the height is worked out, or
  checked if given. Used like a map from a `.tmx`, without `NAME_TILE_WIDTH` and `NAME_TILE_HEIGHT`. `-MD` lists the file.
- `src/tmx.c` and `src/tmx.h` (shared by the v32 tools) read `.vmap` files now.
- Tests: `tests/tilemap.py` and `tests/c/t_tilemap.c` (with `tests/c/tilemap.vmap`). See [docs/USAGE.md](docs/USAGE.md) section 4.

## 2026-12-27 (version `20261227-dev`; release check)

- **Fix (`--stock-mode`, `compile`): the first element of a global array may be set at start-up**: `int[3] a = { g, g + 1, 3 };` stopped
  at "array type is not assignable". From the second element on it worked.
- **Fix (the same): a global struct may be copied from another**, `P p = q;`, also as an element or member. It was "not a compile-time
  constant"; the stock compiler takes it.
- **Fix (the same): an initializer that calls a function returning a struct** (which the stock compiler does not have), such as
  `int x = f().m;`, overwrote the stack before `main`. The start-up function now has a frame for such temporaries.
- C (without `--stock-mode`) is as before: there a global's initializer has to be constant. Tests in `tests/stockc/t_stock_constinit.c`.
- **Library**: `fwrite` and `fread` on a memory file (a file on the memory card is one while it is open) move the whole block with `memcpy` instead of word
  by word. A game that saves some 1,700 words took more than a frame for writing and reading back alone. What they return, the flags they set
  and where they leave the file have not changed; without memory for the whole block `fwrite` still writes as much as fits. Checked in `tests/c/t_libc_stdio.c`.
- **`make mancheck` failed wherever mandoc is installed**: `mandoc -Tlint` stops at STYLE notes (lines over 80 bytes, about 100
  of them), so `make check` and `make test` failed there. It now runs `mandoc -Tlint -Wwarning`, and the two warnings left are
  fixed: a `.PP` right after `.SS` in v32cc(1) (English, Spanish, French) and an unclosed quote in v32term(3).
- Checked: `make check` (stagetest 169, hintstest 184, debugtest 245, and the rest) and `make test` with the stock `assemble` and
  v32sim's `vrun` all pass.

## 2026-12-25 (version `20261225-dev`; V32SYNTH without clicks)

- `src/v32synth.c` (the copy shared by the v32 tools) has a new MIDI importer; nothing here uses it.
- **Fix (library): the V32SYNTH player clicked.** A note that began while another sounded, a note that ended in the
  middle of its wave, and a large step of a short envelope made the sound jump, which was heard as crackling
  (HULLABAHUE's music). The player now starts a note, and moves a voice whose volume takes a large step, where its
  wave is as high as what was heard last, and lets a finished note run to the end of its wave. For `sine`, `triangle`,
  `nestri` and the soft waves; `saw`, the pulses and the noises are made of jumps and play as before.
- The bank holds 65 heights for each of these waves in use, and the high half of instrument word 19 says where they
  are (the low half is the loop end, as before). An object file with a bank from an older v32cc plays without the
  change. `inc/v32synth.h`, `src/v32synth.c`; test in `tests/synth.py`; [docs/SYNTH.md](docs/SYNTH.md), "No clicks".

## 2026-12-24 (version `20261224-dev`; Tiled maps)

- **`#tilemap NAME "level.tmx" ["Layer"]`**: a layer of a Tiled map (the first tile layer, or the one named) as
  `static const int NAME[height][width]` in ROM (also with `--stock-mode`), with the macros `NAME_WIDTH`, `NAME_HEIGHT`,
  `NAME_TILE_WIDTH` and `NAME_TILE_HEIGHT`. The tile numbers are those of `tiled2vircon`. The file is looked for like that of
  `#texture`, `-MD` lists it, and `-E` writes the array out. The reader is `src/tmx.c`, the same in every v32 tool that reads
  `.tmx`. Tests: `tests/tilemap.py` and `tests/c/t_tilemap.c`. See [docs/USAGE.md](docs/USAGE.md) section 4.

## 2026-12-24 (version `20261224-dev`; words of -1 in files)

- **Fix (library)**: `fwrite` stopped at a word of -1, and `fread` ended there, because both took it for `EOF`. A file that held one was cut short:
  on a memory card, a save with 32 flags packed into a full word (0xFFFFFFFF) could not be written, and the good save before it was replaced by
  the short one. Both now look at the stream's error and end-of-file flags. Checked in `tests/c/t_libc_stdio.c`.

## 2026-12-20 (version `20261220-dev`; POSIX names for v32nix, headroom for the on-system linker)

- **`synth_volume_voice(voice, v)`** in `<v32synth.h>` ([docs/SYNTH.md](docs/SYNTH.md), `v32synth(3)`): persistent
  independent volume for each of the 12 voices, 0..15 and 15 at the start, multiplied by the existing master and group
  volumes. Invalid voice numbers are ignored; level 0 mutes without stopping the sequencer, and starting or stopping a
  cue preserves the level. This allows one song to unmute individual instrument stems without restarting it. The state
  uses the previously unused word in each voice. `tests/synth.py` checks independent levels, clamping, invalid voices,
  mute/unmute and persistence through `v32sim --spu-trace`.
- **Library** (`libc/posix3.c`, `fnmatch.c`, `glob.c`, `regex.c`, `sem.c`; headers `regex.h fnmatch.h glob.h semaphore.h sys/uio.h sys/resource.h sys/sysmacros.h`):
  `getsid sync killpg tcgetpgrp tcsetpgrp ctermid getpass mknod readv writev getrlimit setrlimit`, `fnmatch`, `glob`, the POSIX regular expressions, and
  `sem_*` (see docs/POSIX.md section 4). Tests: `tests/c/t_libc_regex.c` (257 checks, the expected values taken from glibc's `regcomp`/`regexec`/`fnmatch`) and
  `tests/c/t_libc_posix3.c` (25). Known differences from glibc: `a**` in a BRE (undefined by POSIX); `glob` collapses `//`.
- **Memory of the stages** (`src/util.c`): with `-DV32CC_STAGE=n` (or `-DV32CC_ARENA_REUSE`) `xfree` of a block from the permanent arena puts it on a free list
  (exact sizes up to 32 words in bins, larger blocks first-fit with splitting; the unused end of a chunk is given to the lists too), and `arena_alloc` takes from
  them before it starts a new chunk. On v32nix the link of `twebserv` by the on-system `v32ld` had run out of memory (heap break 387 K words of 507 K); now the break is
  313 K words. `--stats` prints "reused from freed blocks and chunk ends". Hosted builds without the flag are unchanged.
- **`-DV32CC_NO_TONE`** leaves the `#tone` synthesiser (`src/v32synth.c`) out; `#tone` is then an error that says so. The v32nix stages are built this way
  (`v32cpp` 348,908 to 281,192 bytes).

## 2026-12-19 (version `20261219-dev`; V32SYNTH: bracket fix, soft waves)

- **Fix (V32SYNTH)**: a bracket ends an instrument's name. `[c @maj]2 d` and `@maj[c]2` were written out as `@majd` and `@majc` and refused as unknown instruments.
- **V32SYNTH: eight soft waves**: `wave=epiano`, `organ`, `strings`, `reed`, `flute`, `brass`, `marimba` and `choir`, mellower than `saw` and the pulses. They follow the old waves in the list, so every existing `.tone` file gives the same data. Documented in `docs/SYNTH.md`. The same `v32synth.c` and `v32synth.h` as in v32lua 20261219-dev.

- **Docs: Spanish and French in line with the English.** README, docs/USAGE and `v32cc(1)` in Spanish and French now cover
  the 64-bit `long long` (`--long-long=64`, docs/LONGLONG.md) and the TLSF heap (`<v32tlsf.h>`, `--malloc=tlsf`,
  docs/TLSF.md): the "What it does" sentences and documentation links, the compile-step option list, the two C library
  table rows, the "Known limits" bullet, and in the man pages the two options, the types paragraph, LIMITATIONS and SEE
  ALSO. Also the `tests/outdirs.py` line in the README's test list, the paragraph on the translated files moved to where the
  English has it, "five directives" (with `#tone`) in USAGE section 4, and the `NO_OPT=1` / `V32OPT` / `V32OPT_FLAGS`
  paragraph of "Optimizing", and the labels an `asm` block may define. LONGLONG.md and TLSF.md stay English only.

## 2026-12-18 (version `20261218-dev`; globals zeroed at start; separate music and effects volumes)

- **Fix: the start code zeroes the globals** (`src/gen.c: emit_clear_globals`). It relied on the console's RAM being zero:
  it is at power-on, and StandardBios leaves it so, but the BIOS runs first, and one that keeps variables in RAM leaves them
  there. V32LOGO (V32BASIC) stopped at its first frame with INVALID MEMORY READ in the DesktopEmulator with such a BIOS: a
  -1 lay in a voice of the V32SYNTH player. Now `CR`/`DR`/`SR` and one `SETS` clear the words of the globals before anything
  else runs, for a cycle a word, also in programs with a `#tone` or `--hosted`. Left out under `--data-after-text` and
  `--pic-data` (the loader clears them), `--ffi-c-heap` (v32lua starts that program), and with the new `--no-clear-globals`.
  Variables at a fixed address (`int x @ 0x...`) are not touched. Found with v32sim's new `--dirty-ram`. Test: in
  `tests/linkerr.py`. The documents said "RAM is assumed to be zero".
- **Fix: `<binary path>` was wrong on every host but Linux** (`src/util.c: path_cwd`, under `#ifdef __linux__`). On macOS
  and the BSDs v32cc never knew its current directory, so `-o obj/g.asm --rom-xml obj/g.xml` wrote `obj/g.vbin` instead of
  `g.vbin` and packrom looked for `obj//obj/g.vbin` (found building V32LOGO on a Mac with its `Make.sh`). `getcwd` is used on
  every POSIX host now, and where there is none (Windows, the console) two relative names are compared as they are
  (`path_relative_to`). This also corrects the relative names of `embedded` files, of `-MD` rules and in the build
  scripts there, and the scripts' search for a parent's `obj/` (`src/buildscript.c: dir_exists`). Linux output is unchanged.
  Checked with builds that take the other hosts' code (`CFLAGS="-O2 -U__linux__ ..."`), where `make check` passes; not run
  on a Mac or on Windows.
- **`synth_volume_music(v)` and `synth_volume_sfx(v)`** in `<v32synth.h>` ([docs/SYNTH.md](docs/SYNTH.md),
  `v32synth(3)`): the volume of voices 1 to 8 (SPU channels 4 to 11) and of voices 9 to 12 (channels 12 to 15), 0..15 and
  15 at the start, as in v32as's player (`_synth_volume_music`, `_synth_volume_sfx`). A voice's channel volume is now
  envelope x instrument volume x note volume x `synth_volume` x its group's volume; a change applies at the next
  `synth_update`, also to notes sounding; level 0 is silent, not stopped. `synth_volume` is the master, unchanged. With
  the levels at 15 the SPU writes are the same, bit for bit (checked with `v32sim --spu-trace` on a song). Cost: about 12
  instructions more for each sounding voice a frame, two words of RAM.
- Test `tests/synth.py`: the three levels' effect on the SPU channel volumes (needs v32as and v32sim, else skipped).
- **`v32_card_file(index, name)`** in `<v32card.h>` lists the memory card's files (name and size), in `v32card(3)`, tested
  in `tests/c/t_card.c`; used by V32BASIC's `CARDFILE$`.

## 2026-12-18 (version `20261218-dev`; `#tone` in the Spanish and French documents)

- **Documentation only.** README.es.md and README.fr.md gain the V32SYNTH bullet ("Música y efectos de sonido desde un
  archivo `.tone`" / "Musique et effets sonores depuis un fichier `.tone`"), docs/USAGE.es.md and docs/USAGE.fr.md the
  `#tone` row of the cartridge hint table, and the Spanish and French `v32cc(1)` pages the `#tone` directive, its paragraph
  and `v32synth(3)` under VÉASE TAMBIÉN / VOIR AUSSI, translated from the English pages. The compiler, the libraries and
  the English documents are unchanged apart from the version stamps.

## 2026-12-17 (version `20261217-dev`; V32SYNTH: `#tone` and `<v32synth.h>`)

- **`#tone NAME "file.tone"`** ([docs/SYNTH.md](docs/SYNTH.md), `v32synth(3)`): V32SYNTH, the tone synth shared with
  v32lua, v32c++, V32BASIC and v32as. The directive reads the `.tone` file (instruments, songs and sound effects in MML),
  writes one `v32synth_<wave>.wav` per waveform used next to it and adds it as a `#sound`, puts the bank in ROM as
  `const int v32synth_bank_NAME[]`, defines `NAME_<song|sfx|instrument>`, includes `<v32synth.h>` and adds the `.tone`
  to `-MD`. Errors name the `.tone` file and line. The same `#tone` in several units links once (the bank is read from a
  header-like source, so the link merges it).
- **`<v32synth.h>`**: the player, in C with a few `asm` lines for the SPU, `pow` and `sin`: `synth_update`, `synth_play`,
  `synth_sfx`, `synth_stop`, `synth_stop_music`, `synth_playing`, `synth_music_playing`, `synth_note`, `synth_volume`.
  12 voices on SPU channels 4..15. 330 cycles a frame idle, 1,270 mean with a 7-voice song and effects; the cartridge's
  SPU output is the same, sample for sample, as v32lua's for the same file.
- `src/v32synth.c` / `src/v32synth.h`: the format reader and table writer, shared with v32lua (same file).
- Test `tests/synth.py` (15 checks; in `make check` and CTest). A program without `#tone` compiles to the same assembly
  as before.
- **Fix: the CMake build** links `src/parse_wide.c` (the 64-bit `long long` code; `v32cc` and `v32cc1` failed to link with
  undefined `wide_*` references) and builds the archives `make libc` builds: `libc-ll64*`, `libc-v32nix-ll64*`,
  `libv32ll*` and the six `libv32tlsf*`, so `--long-long=64` and `--malloc=tlsf` work from a CMake build and install
  (CTest `hints` needed them). Both were missing since 20261213-dev.
- `make version` also stamps a README version such as `20261208b-dev` (a letter after the date); the READMEs had kept
  that one.

## 2026-12-13 (version `20261213-dev`; 64-bit `long long` and a constant-time heap, both opt-in)

- **`--long-long=64`** (experimental; [docs/LONGLONG.md](docs/LONGLONG.md)): `long long` becomes two words, low word first,
  carried by address like a struct; every operation is a call to `libv32ll.v32a` (`rtlib/v32ll.c`, linked automatically),
  constants are folded in 64 bits, C99 constant typing, `LLONG_MAX`/`ULLONG_MAX`, `int64_t`/`uint64_t`/`intmax_t` and
  `PRId64`/`SCNd64` follow. Hosted: `libc-ll64*.v32a` with `printf`/`scanf` `ll j q`, `strtoll strtoull atoll llabs lldiv
  strtoimax strtoumax llrint llround`. Predefines `__V32CC_LONG_LONG__` 64 and `__SIZEOF_LONG_LONG__` 2. Not supported:
  `switch` on `long long`, `long long` bit-fields, address initializers; not with `--stock-mode`. The option is not
  called `-std=c99`: `double` is still binary32, and there are no VLAs, `_Complex`, `<tgmath.h>` or wide I/O
  ([docs/CONFORMANCE.md](docs/CONFORMANCE.md)). Tests `t_longlong64` (69 checks), `t_longlong64_hosted` (23).
- **`<v32tlsf.h>` and `--malloc=tlsf`** (experimental; [docs/TLSF.md](docs/TLSF.md), `v32-tlsf(3)`): a two-level
  segregated-fit heap, constant time for `alloc` and `free`, one word of overhead per block, immediate merging, several
  regions and a grow hook, double-free and bad-pointer detection, `V32_TLSF_CHECK` poisoning, `v32_tlsf_check` and
  statistics. `--malloc=tlsf` puts the `malloc` family on it: bare programs (misc.h's four bodies are skipped, the header is
  unchanged; `libv32tlsf[-null0][-std].v32a`) and hosted (`libv32tlsf-hosted[-std].v32a`, `v32_set_heap`/`v32_heap_info`
  kept, `sbrk` growth under v32nix). `free` already returned memory with both earlier allocators; the stock one's cost
  grows with the number of blocks (739 vs 475 cycles per operation at ~300 live blocks, 3364 vs 454 at ~1500). Tests
  `t_tlsf`, `t_tlsf_null0` (37 checks each), `t_malloc_tlsf` (11), `t_malloc_tlsf_hosted` (12).
- The hosted allocator moved from `libc/stdlib.c` to its own member, `libc/malloc.c` (unchanged code), so another archive
  can replace it. `make install` now also installs the `ll64`, `libv32ll` and `libv32tlsf` archives.
- `tests/run.py`: markers `LONG-LONG=64`, `MALLOC=TLSF`, `NULL=<n>`.
- Default output unchanged: every bare-mode test compiles to the same assembly as `20261208d-dev`; hosted programs contain
  the same code in a different order (the allocator is now a separate library member).

## 2026-12-08 (version `20261208d-dev`; asynchronous input)

- **`<aio.h>`** and `libc/aio.c`: `aio_read aio_write aio_error aio_return aio_suspend aio_cancel`, done with up to four
  helper threads as glibc does it (v32nix D97; Molay chapter 7). `SIGEV_SIGNAL`, `SIGEV_NONE` and `SIGEV_THREAD` (the
  function runs on the helper). A signal handler may start the next request. Only a request that has not started can be
  cancelled; no `lio_listio`, no `aio_fsync`.
- `<signal.h>`: `SIGIO`/`SIGPOLL` (29), `union sigval`, `struct sigevent`. `<fcntl.h>`: `O_ASYNC`/`FASYNC`, `F_SETOWN`,
  `F_GETOWN` (a negative owner, a process group, is not mistaken for an error). `<errno.h>`: `EINPROGRESS`, `ECANCELED`.
- `-lrt`, `-lcurses` and `-lncurses` are accepted and ignored, like `-lm`.
- The man page `v32cc-libc(3)` no longer lists the System V IPC headers as missing.
- Test: `tests/c/t_libc_async.c` (a fake kernel). The helper threads themselves are tested on v32nix.

## 2026-12-08 (version `20261208c-dev`; System V message queues)

- **`<sys/msg.h>`** and `msgget msgsnd msgrcv msgctl` in `libc/ipc.c`, for v32nix's system calls 107-110 (its D95). Sizes
  are words of text, not counting `mtype`. `<errno.h>` has `ENOMSG` (42). `tests/c/t_libc_ipc.c` covers them.

## 2026-12-08 (version `20261208b-dev`; System V shared memory and semaphores)

- **New headers `<sys/ipc.h>`, `<sys/shm.h>`, `<sys/sem.h>`** and `libc/ipc.c`: `ftok shmget shmat shmdt shmctl semget
  semop semctl`, for v32nix's system calls 100-106 (its D94; Molay chapter 15). Constants are Linux's; records are a word
  per member; sizes are in words. The program defines `union semun`, as on Linux; `semctl` reads its fourth argument only
  for the commands that have one. No message queues. Without a kernel every call fails with `ENOSYS`.
- `<errno.h>` has `EIDRM` (43), and `strerror` knows it. `<sys/types.h>` has `ushort`. `<sys/syscall.h>` has 99-106.
- Test: `tests/c/t_libc_ipc.c` (a fake kernel). `docs/POSIX.md`, `man 3 v32cc-libc`.

## 2026-12-08 (version `20261208-dev`; a small link stage for the console)

- **`-DV32CC_SMALL_LINK`** builds the compiler without the `clobbers=` analysis (`clobbers.c`) and without the
  build-script writer (`--build-scripts`, `buildscript.c`, now an error in such a build). It is for the `v32ld` stage
  that runs on v32nix, where there is no v32opt to read the lists and every word of code is a word of heap the link does
  not get: the stage had grown from 88,938 to 105,193 words of image, and linking `examples/molay/twebserv.c` with
  `socklib.c` on the system failed with `v32ld: error: out of memory`. With the switch the image is 82,630 words and the
  link works. Host builds do not set it and are unchanged. `src/clobbers.c`, `src/buildscript.c`.

## 2026-12-05 (version `20261205-dev`; other media formats and one set of messages in the build scripts)

- **Makefile: the first `make` learns the included files.** The run that writes the `Makefile` writes no dependency file, so the first `make` took the output as current and a changed include went unnoticed. The compile rule now touches a stamp (`NAME.d.made`), and `make` compiles again whenever something else wrote the output last (the generating run, `Make.sh`, a command typed by hand).
- **MEDIAtoVIRCON in the asset conversion.** PNG and WAV are converted by `png2vircon` and `wav2vircon` as before;
  MEDIAtoVIRCON stands in when the stock converter is not found (`FORCE_MEDIACONV=1`: always). Other media (`.jpg`,
  `.gif`, `.bmp`, `.tga`, `.webp`, `.mp3`, `.ogg`, `.flac`, ...) are converted by it; `MEDIACONV` names the program. In
  a BIOS build the sounds it converts get `--bios`. A project with only PNG and WAV does not need it.
- **The same messages in every tool's scripts**: `note: v32opt not used -- skipping the optimized (Opt) build`,
  `warning: v32opt failed -- skipping the optimized (Opt) build`, `warning: the optimized code did not assemble --
  skipping the optimized (Opt) build`, `warning: the optimized cartridge was not packed`, `ERROR: NAME is needed to
  build, but was not found in PATH`, `ERROR: NAME is needed to convert media other than PNG and WAV, but was not found
  in PATH`. The shared part of the generators is `v32build.h`, the same file in v32as, v32cc, v32c++ and v32lua.
- **Media paths.** Assets that would become the same `.vtex` / `.vsnd` file (`a.png`, `a.jpg`) get `_2`, `_3`.
- **`--title-opt=TEXT` and `--no-diff-opt-title`** set the title of the optimized cartridge.
- **`Make.sh` and `Make.bat`** change into their own folder first and take `V32CC`, `PACKROM`, `PNG2VIRCON` and
  `WAV2VIRCON`.
- **`Makefile`.** A failing optimized step is now a warning and `make` succeeds with the regular cartridge, as the
  scripts do (it used to stop). The assembly rule lists the first source as a prerequisite. `make clean` removes the
  `-g` debug files too.
- `src/buildscript.c`, `src/v32build.h`, `src/main.c`, `src/preprocess.c`; `--help`, README, `docs/USAGE*.md` and man
  pages (en/es/fr). Tests: `tests/outdirs.py`.

## 2026-12-04 (version `20261204-dev`; `clobbers=` lists; the optimizer in the generated scripts is configurable)

From the v32opt tutorial of v32ref (chapter 12 had to add the lists by hand).

- **`;@fn ... returns=0`** on a function returning `void` (none with inline asm, `naked`, or a `main` given `argc`/`argv`).
  v32opt counted R0 live at every `ret`, so `loop-unroll-partial` refused every loop of a void function; v32ref's
  chapter 13 example: `brighten` at `-O3` from 655 to 514 cycles per call (1272 to 1472 bytes). Scroller `-O3`: 26416 to
  26636 bytes, 7889 to 7877 mean cycles per frame, the same frames; C Pong unchanged. `tests/hints.py` checks it.
- **`;@fn ... clobbers=`.** docs/HINTS.md said v32opt worked the lists out itself; it does not, it only reads them, so
  every v32cc program lost the register promotion across calls that v32lua programs get. The link now computes, for every
  function, the registers a call may change (its callees' included), and writes them on its `;@fn` line (`src/clobbers.c`,
  a pre-pass in `gen_image`; docs/HINTS.md says what makes a function unlisted). The divide helper gets a `;@fn` line.
  Measured with v32opt: the chapter 12 program at `-O2` reaches the hand-edited result (656 cycles for `sum`) with no hand edit;
  C Pong (`-O3`) 17252 to 17156 bytes, 1735 to 1724 mean and 3587 to 3576 most cycles per frame; Scroller (`-O2`) 27292 to 26588 bytes and
  11757 to 10817 mean cycles, the same frames (signatures) in every build. New tests: exact lists and an independent check
  of every list in `tests/hints.py`, `tests/c/t_clobbers.c` (fails when a list leaves a register out).
- **`make optexec` builds `HOSTED-LIBC=` tests as `make test` does.** `tests/optexec.py` gave every hosted test
  `--hosted`, so `t_libc_curses_tty` (`HOSTED-LIBC=v32nix`) was linked with the wrong library flavour and timed out at
  every level, unoptimized too. It now passes `--hosted-libc=NAME` like `tests/run.py`.

- **`V32OPT` and `V32OPT_FLAGS` in the generated scripts.** `Make.sh`, `Make.bat` and the Makefile ran `v32opt -O3` by name, so
  the only choice was the twin or no twin (`NO_OPT`). They now take the optimizer from `V32OPT` (default `v32opt`) and its options
  from `V32OPT_FLAGS` (default `-O3`), the variables v32as's scripts already used: `V32OPT_FLAGS=-O2 ./Make.sh`,
  `make V32OPT_FLAGS="-O3 -fno-inline"`. Without either variable the scripts do what they did (`src/buildscript.c`;
  docs/USAGE and docs/TOOLS say so).
- **A failed optimized build no longer fails the build.** In `Make.sh` and `Make.bat` a v32opt error (a bad `V32OPT_FLAGS`, an
  optimizer crash) ran `abort_build`, so `BUILD FAILED` came before the regular cartridge was even assembled. Like v32as's and
  v32lua's scripts, the twin's steps now only warn (`warning: v32opt failed -- skipping the optimized (Opt) build`,
  `warning: the optimized code did not assemble -- ...`, `warning: the optimized cartridge was not packed`) and the regular
  cartridge is built. The generated Makefile is unchanged: there a failed twin rule still stops `make`, as make rules do.
- **An old optimized cartridge is removed.** `Make.sh` and `Make.bat` delete `bin/NAMEOpt.v32` before building, so after a
  build that skipped (`NO_OPT`, no v32opt) or failed the optimized steps, `bin/` never holds a twin of an older program.
  The generated Makefile does the same for a skip: without the twin (`make NO_OPT=1`, no v32opt), `all` runs a
  `drop-stale-opt` rule that deletes `bin/NAMEOpt.v32` (a recipe, so `make -n` and `make clean` do not). A failed twin
  rule still stops `make`, as make rules do. `tests/outdirs.py` checks both (`make check`).
  Checked: `make test` with the console tests (248 passed).

## 2026-12-03 (version `20261203-dev`; generated scripts with `-g`, compiler-made functions in lint)

Two reports from a tutorial writer.

- **Generated build scripts with `-g` failed on the optimized twin.** `Make.sh`, `Make.bat` and the Makefile asked `v32as -g --map obj/xOpt.asm.debug`
  for the `Opt` build, but `v32opt` does not write that side file ("cannot read ... BUILD FAILED"). `v32as -g` reads the `;@src` markers
  that `v32opt` keeps, so the twin is now assembled with plain `-g`; the regular build keeps `--map` (`src/buildscript.c`).
- **`-Wall` warned about `__v32_dyninit`** ("static function '__v32_dyninit' is defined but not used") for a global initialized from a
  non-constant expression (`int x = SPEED * 100;` with `--stock-mode`). The unused-function check now skips the compiler's own `__v32_*`
  functions (`src/lint.c`).
- **`--archive` stopped on an object with a `#texture` or `#sound` hint** ("unknown record in object"): the object's `from PATH` line (where the file is) was not among the header lines the archive splitter knows. It is now (`src/objfile.c: split_object`); the link of the archive lists the texture, as for a plain object. An archive still does not pass on `#title` and `#version`.

## 2026-11-29 (version `20261129-dev`; constants in global initializers)

Two reports from a tutorial writer: `const int terrainCols = 100; struct L b = {"x", 0, terrainCols};` ("invalid initializer") and
`int n = sizeof(arr) / sizeof(arr[0]);` at file scope.

- **`sizeof(arr) / sizeof(arr[0])` was already a constant** in every mode (global and `static` initializers, array sizes, `case`
  labels, enumerators, also with `-c` and in the stages); it did not reproduce with this version, so no code change. Now covered by
  `tests/c/t_constinit.c` (values checked on the console, whole-program and separate builds, both assembly syntaxes) and
  `tests/constinit.py`.
- **A `const` object in a global initializer** is not a constant expression in C, so the default mode keeps rejecting it, and
  rejects it by name: `initializer element is not a compile-time constant: 'terrainCols' is a const object, not a constant
  expression in C (the stock compiler accepts this: --stock-mode ...; or use a #define or an enum constant)` (it said `invalid
  initializer`); as an array size, `'N' is a const object, not a constant expression in C: use a #define or an enum constant`.
  In the stock dialect (`--stock-mode`, v32cc run as `compile`) it was already accepted: the initializer runs at start-up, as in the
  stock compiler. The stock compiler itself does not accept a `const` object as an array size ("variable length arrays are not
  allowed"), so that stays an error in both modes.
- **Fixed, stock dialect: a `const` global initialized at start-up.** `const int b = a / 4;`, `const int c = f();` and `const L s =
  {"x", n};` failed with `assignment to const-qualified object`: the start-up store into the `const` object is now allowed
  (`assign_to_const_ok`, `src/parse_expr.c`, `src/parse_init.c`); the stock compiler takes them.
- **Tests**: `tests/constinit.py` (part of `make check` and a CTest test: both reports in the default and stock modes, `-c`,
  `-O1`, as `compile`); `tests/c/t_constinit.c` and `tests/stockc/t_stock_constinit.c`; `tests/run.py` also runs `tests/stockc` and builds a test with
  `STOCK-MODE` in its first lines with `--stock-mode` (whole program only: the mode ignores `-c`).
- **Docs**: the table of docs/USAGE (en/es/fr), section "As a drop-in for `compile`", has the `const` initializer row.
- **Build scripts honour `NO_OPT`** (from the v32cc tutorial in v32ref, whose `make examples` builds every example with
  `NO_OPT=1 ./Make.sh`, as v32as's scripts allow): the generated `Make.sh` and `Make.bat` skip the optimized twin when the
  environment variable `NO_OPT` is set (non-empty), and the generated `Makefile` when `make NO_OPT=1` is given. The note reads
  `v32opt not used -- skipping the optimized (Opt) build`. v32cc(1) and docs/USAGE (en/es/fr) say so.
- **Fixed: the generated scripts after `rm -rf obj`.** `v32cc src/main.c src/player.c -o obj/game.asm --rom-xml obj/game.xml; rm -rf obj bin; ./Make.sh`
  stopped at packing with `cannot open input file "obj/gameOpt.xml"`: the script's own compile passes `--no-build-scripts`, and
  the Opt definition was only written beside the scripts. `--rom-xml` now always writes NAMEOpt.xml with the definition (also
  with `--no-build-scripts`), so whatever a script or Makefile runs makes every file it needs later. The generated Makefile
  also ran v32cc once per target of `obj/game.asm obj/game.xml obj/gameOpt.xml:` (twice or three times with `make -j`): the XML
  files now depend on the assembly with no recipe of their own, as in the Makefile of docs/USAGE section 3, so one run makes all three
  (no GNU make 4.3 grouped target needed).
- **Fixed: `<binary path>` is relative to the XML.** `v32cc src/main.c -o build/g.asm --rom-xml obj/g.xml` wrote `build/g.vbin`
  (relative to the current folder) and packrom looked for `obj//build/g.vbin`; it is now `../build/g.vbin`, in game.xml and
  gameOpt.xml alike (the .vtex / .vsnd names were already relative to the XML, and the scripts convert them to that place).
- **Fixed: the Makefile's pack rules create `bin/`** (`obj/game.asm` there but no `bin/`: `cannot open output file "bin/game.v32"`).
- **Fixed: a missing `#texture` / `#sound` image** was taken from the current folder (`"nothere.png"` in `demos/missing.c` became
  `../nothere.png` in the script); it is now resolved from the including file's folder as a found one is, and a new `-Wrom-hint`
  warning names the path as written and where it looked: `#texture file "nothere.png" not found (looked in 'demos', 'inc', '.')`.
- **New warnings.** `--assembler=assemble` (or `V32CC_ASSEMBLER`) without `--standard`: the scripts would feed the enhanced syntax to
  the stock assembler, so v32cc warns (`-Wbuild-script`) and suggests `--standard`; the assembly is unchanged. `#version 3`
  (no dot) is accepted as before, but packrom refuses it, so it warns (`-Wrom-hint`); docs/USAGE (en/es/fr) now show `3.0`.
- **Docs.** docs/USAGE (en/es/fr): `-v` does not show what was read (only `-MD` / `-MMD` do); `#title`, `#version` and the
  `#texture` / `#sound` lists are stored in objects (checked with a separate build: the link writes the objects' title and version),
  not only the lists; the paragraphs for the Opt XML, the binary path, `bin/`, `--assembler` and the missing-file warning. v32cc(1)
  (en/es/fr): the same, and `#title` / `#version` say the last one seen wins, as the code and docs/USAGE do (it said the first).
- **Tests**: `tests/outdirs.py` (part of `make check`) runs the issue's sequence with stand-in stock tools (Make.sh and the Makefile
  after `rm -rf obj bin`, with and without `bin/`, `make -j`), and checks the XML paths for three layouts, the missing-file
  warning and script paths, the `assemble` warning and the `#version` warning.
- Version `20261129-dev`.
- **Fixed: `#texture` / `#sound` places through `-c` and `-E`.** A hint whose file was missing was stored in the object (and in the
  `#pragma v32cc texture "file"` line of `-E`) without the place the whole-program build uses, so a later link converted it from the
  current folder. The place (the absolute path where the file was found, or where the including file's folder would have it) now
  travels: an optional `from PATH` line after a `texture` / `sound` line of the `.v32o` (docs/OBJECT-FORMAT.md) and an optional second
  string on the `#pragma v32cc texture` / `sound` line (docs/STAGES.md, v32cpp(1)); the first unit's place wins when two give the same
  hint. A link from any folder now writes the same converter lines as the one-step build. Tests in `tests/outdirs.py`.
- **A struct tag as a type name** (`struct P{int x;}; P p;`) was accepted silently in C mode: the stock headers need it (`date_info`,
  `time_info` in `time.h`, `malloc_block` in `misc.h`). Still accepted in every mode, but there is now a warning kind `tag-as-type`
  (off by default, on with `-Wall` / `-Wextra`, in `--list-warnings`): given for user code, never for the compiler's own headers
  nor in the stock dialect. The rule is written down in docs/CONFORMANCE.md, USAGE (en/es/fr, the drop-in table) and v32cc(1) (en/es/fr).
  `tests/tagtype.py` (part of `make check` and a CTest test).
- **Documented, not changed: stock `time.h` `translate_date`** treats a year divisible by 400 (2000) as a common year (checked by running
  it: 1 March instead of 29 February, "December 32"). The header stays unmodified; docs/CONFORMANCE.md (stock-header notes) and
  vircon32-time(3) give the correct rule and a workaround.
- **`limits.h` matches the narrow types** (the author's decision, item 1 of CONFORMANCE's "Decisions needed"): `SCHAR_MIN`/`SCHAR_MAX`
  are -128/127, `UCHAR_MAX` 255, `SHRT_MIN`/`SHRT_MAX` -32768/32767 and `USHRT_MAX` 65535, as `signed char`, `unsigned char`, `short` and
  `unsigned short` really wrap and as `stdint.h` already said. `CHAR_BIT` stays 32 and `CHAR_MIN`/`CHAR_MAX` the `int` range (plain `char`
  is a whole word). CONFORMANCE documents the departure from ISO C (`UCHAR_MAX != 2^CHAR_BIT - 1`); USAGE (en/es/fr) updated.
  New `tests/limits.py` (part of `make check` and a CTest test) checks the limits against the types with `_Static_assert`.

## 2026-11-28 (version `20261128-dev`; output folders)

- **Missing output folders are created.** `-o obj/game.v32o` used to fail with `cannot open output file "obj/game.v32o"` in a
  tree without `obj/`. Now every file v32cc and its stages write has its missing parent folders created first (`fopen_out()`
  in `src/util.c`: `mkdir` on POSIX, `_mkdir` on Windows, then the open is retried): the output of `-c`, a link, `-E` and
  `--archive` (`open_output`), `--rom-xml` and its `NAMEOpt.xml` twin, `-MD` / `-MF` dependency files (and the stage
  drivers' final one), and the `.sym` and `.debug` side files. A path that cannot be a folder (a plain file in the way) fails as
  before, with the same message and status. The build scripts' folder is not created. The console build (v32cc built by v32cc)
  has no folders to make and is a plain `fopen`.
- **Tests**: new `tests/outdirs.py` (part of `make check`, and a CTest test): fresh nested folders for `-c`, link, `-g`,
  `--rom-xml`, `-MF`, `--archive`, `-E`, and `v32cc1` / `v32ld` when built; a plain file in the way still fails.
- **Docs**: README (en/es/fr), docs/USAGE (en/es/fr) and the `-o` entry of the man pages of v32cc, v32cc1, v32cpp and v32ld
  (en/es/fr) say that a missing output folder is created.
- Version `20261128-dev`.

## 2026-11-26 (version `20261126-dev`; release preparation, continued)

- **Translations.** README.es.md / README.fr.md, docs/USAGE.es.md / USAGE.fr.md and the section 1 man pages in `man/es/man1` and
  `man/fr/man1` (v32cc, v32cc1, v32cpp, v32ld); the language-links line is at the top of the READMEs. The design documents and the
  library pages (section 3) stay English only.
- **`DEST_LANG=en|es|fr`** (default `en`) for `make install` / `make sysinstall`: the documents (new `scripts/install_docs.sh`) and
  the section 1 man pages are installed in that language under their usual names, in English where a translation is missing. CMake
  installs the translated documents and `man/{es,fr}/man1` into `<manroot>/{es,fr}/man1`.
- **`make version`** takes `VERSION=` (`V=` still works) and `VDATE=`; with neither it reads the version from `inc/v32cc.h` and stamps that one. It stamps the `.TH`
  line of every man page, translations included, with the date in the page's language ("November 26, 2026", "26 de noviembre de
  2026", "26 novembre 2026"), and the version sentence of README.md / README.es.md / README.fr.md, NOTES.md and CHANGES.md.
- **`make archive`** cleans first and writes `../v32cc-project-YYYYMMDD.zip` (the date of `V32CC_VERSION`, not of the day); `make
  clean` also removes `*.zip`, `*.patch` and older `../v32cc-project*.zip`. `.gitignore` ignores `*.zip`, `*.patch`, `build-clang/`,
  `bin-clang/` and `reference/`.
- **Release workflow**: the version job also checks the translated man pages and READMEs and the required files; the zips carry the
  translated READMEs, USAGE and man pages (`docs/v32cc/`, `docs/v32cc/es/man1`, `docs/v32cc/fr/man1`). `.github/release-notes.md`
  brought up to date.
- Version `20261126-dev`.

## 2026-11-25 (version `20261125-dev`; release preparation)

- **Drop-in for the stock `compile`.** Started under the name `compile` (`compile.exe`; a link or a copy) or with the new
  `--stock-mode`, v32cc builds what the stock compiler builds and the programs behave the same. Its command line and output:
  `--standard` assembly, the stock data layout (`--data-base 0 --keep-data`, `const` data in RAM), `-c` accepted and ignored,
  `embedded` paths relative to the current directory (where the stock assembler opens them); explicit options still
  override. Its dialect, where it differs from C (`opt_stock_dialect`):
  - the type prefix of a declaration belongs to every name: `Texture* a = NULL, b = NULL;` declares two pointers (as
    `int[4] a, b;` declares two arrays) (`list_prefix`, src/parse_decl.c);
  - struct and union `==` / `!=`, word by word with `cmps`, as the stock compiler emits it (src/gen.c);
  - an assignment's result is an lvalue, `(B += 17) = x` (the stock test ArrayPositions);
  - globals with run-time initializers (another global, a function call, inside arrays and structs): each unit's
    `__v32_dyninit` stores them at start-up, before `main`, in declaration order (src/parse_init.c, parse_decl.c, link.c);
  - `>>` is logical for `int` too, at run time and when folded;
  - no octal (`010` is ten) and only the stock escapes (`\n \r \t \\ \' \" \xHH`); any other escaped character is
    itself, with a warning, `-Wstock-escape` (`'\0'` is `'0'`);
  - float constants rounded to six decimals, as the stock compiler writes them into its assembly and its assembler reads
    them back (`1.0/3` is 0.333333);
  - `(int*)0` is address 0 (not `NULL`, still -1) and `sizeof "abc"` is 1;
  - include and `embedded` names that differ from the file only in case, or use `\`, are found as on Windows
    (`path_case_fold`, src/util.c: on case-sensitive hosts only).
  Under its own name v32cc is unchanged. v32cc(1) STOCK COMPATIBILITY lists all of it; docs/USAGE.md section 7 has a table.
- **`make realcheck`** (`tests/realcheck.py`, `tests/realcheck_expect.txt`, `tests/shim/SDL.h`, `tests/stockdialect/`):
  v32cc in its drop-in mode against the stock compiler. Finds ComputerSoftware (`CS=`, `../ComputerSoftware`,
  `../ComputerSoftware.git`) or clones it, builds the stock `compile` and `assemble` with g++ (no SDL), compiles each of the
  stock compiler's tests with both, assembles both with the stock `assemble`, and with v32sim's `vrun` compares their RAM:
  all the same but `FunctionPointersArray` (function addresses differ), on the uploaded checkout and upstream 70ed768. It
  compiles the tests in place, so `EmbeddedFile` and `IncludeGuard` are compared too, and runs the probes in
  tests/stockdialect/ (division, shifts, overflow, conversions, float constants, escapes, NULL, structs, switch, ...).
  `CORPUS=1` also clones vircon32/ConsoleSoftware and vircon32/CommunityContent, builds the stock tiled2vircon, replays every
  `compile` line of their Make.sh / Make.bat (after their tile-map steps) with both compilers and runs both cartridge
  programs for 240 frames on v32orun, comparing their GPU and SPU commands: the 75 programs the stock compiler builds all
  build, and the 69 that run issue the same commands (5 BIOS builds are not run; 8 Windows-authored projects that the stock
  compiler cannot build on Linux build with v32cc). This is what found the dialect differences above.
- **`-Wint-conversion`** (off by default; `-Wint-conversion` or `--warn-error=int-conversion` turns it on): a pointer
  stored in an integer or an integer in a pointer without a cast, in an assignment, an initializer (local or global), an
  argument or a `return`. C requires a diagnostic and the stock compiler refuses it (the stock test `Pointers2`); off by
  default so that no existing build (v32c++ output, V32DOS, v32nix) sees a new warning. The constant 0 and `_Bool` are exempt.
- **`#title` / `#version` are kept in objects** (`title` / `version` lines, docs/OBJECT-FORMAT.md) and archives, and handed
  through `-E` as `#pragma v32cc title "..."`, so a link of separately compiled objects and the staged build write them in the
  ROM definition (before, the title was the output's name and the version 1.0). The last one wins, as it always did in a
  whole-program build; a different one is now a warning, `-Wrom-hint`.
- **RAM check at the link.** Globals past the console's 4M words of RAM are an error; within 64K words of the top (the stack's
  room) a warning, as is, with the cartridge C library, globals reaching into its heap (from 1M words; call `v32_set_heap`),
  `-Wram-size`. Not with `--data-after-text`, whose addresses are known only at load time.
- **Numeric options are checked**: `--data-base`, `--null` and `--yield-points=N` refuse a value that is not wholly a number
  (they read garbage as 0).
- **`make test` finds its tools** (`assemble` on PATH, v32sim's oracle copy, or the one `make realcheck` built; `vrun` from
  `../v32sim`, `../v32sim.git`, `../v32sim-project` or PATH; `v32as` from `../v32as[.git]` or PATH; `CS` from
  `../ComputerSoftware[.git]`), and **without them runs `make check` and the link diagnostics**, says what it skipped and
  succeeds (`TEST_STRICT=1`: an error), so a meta build such as v32tools is not failed by a missing tool.
- **Objects are the same on every host**: float constants are written in C99 hex by v32cc itself (`hex_float`,
  src/objfile.c), not with `%a`, which the Windows runtime spells differently (the CI's Windows smoke test caught it).
- Long runs of `case` labels no longer nest (a label followed by another in a block marks an empty statement), so a switch
  of 100000 cases compiles; the nesting limits from the audit are raised above what the compiler took before it (5000
  nested parentheses, 10000 prefix operators, 8000 nested statements), each still short of the host's stack.
- **Every output is written in binary mode, LF on every host**: also the ROM definition (`--rom-xml`), the `.asm.sym` and
  `.asm.debug` files and the dependency files (`-MD`), which were still opened with `"w"` and got CRLF on Windows (the CI's
  Windows smoke test caught cart.xml). `Make.bat` keeps its explicit CRLF. `Make.sh` is made executable on every POSIX host,
  not only on Linux.
- `path_case_fold`'s headers (`dirent.h`, `strings.h`, `sys/stat.h`) are included on every POSIX host, not only inside the
  Linux-only include block where they first landed (macOS failed to build util.c).
- CI: the smoke steps found the binary with `ls`, which fails a missing name under the runner's `pipefail` (macOS,
  Windows); they test the file instead.
- Man pages: `v32as(1)` and `v32asld(1)` in SEE ALSO are marked as the separate v32as project's. README.md and docs/USAGE.md:
  the zip sits beside the other tools (v32tools collection, ExtendedDevTools bundles) without replacing the stock `compile`.
- Version `20261125-dev`.
- **Release builds.** `.github/workflows/release-builds.yml` (after v32lua's): the C library is built and `make check` run once on
  Linux, then the compiler is built for Windows (x86_64, arm64), macOS (x86_64, arm64), Linux (x86_64, arm64, Raspberry Pi armv7
  and armv8) and, optionally, OpenBSD and Haiku, and packed into zips laid out as the Vircon32 `v32tools` folder (`v32cc`,
  `include/v32cc/`, `library/v32cc/`, `docs/v32cc/`). A `release` run makes a draft GitHub release with `SHA256SUMS.txt` and
  `.github/release-notes.md`. `.github/workflows/ci.yml` runs `make check`, the smoke test and gcc, clang and CMake builds on
  every push; macOS and Windows build the compiler and run the smoke test against the Linux build.
- **`scripts/smoke_test.sh`** (paths given to it, `SMOKE_OUT` and `SMOKE_REF` may be relative: the CI's first run lost its
  reference outputs because they were written relative to the script's scratch directory; uploads now fail when empty): runs a compiler from the zip layout and checks `--version`, a bare program in both syntaxes,
  `--hosted` with each of the four libraries, `-c` / `--archive` / link, and `#title` / `#texture` with `--rom-xml`. With
  `SMOKE_REF=dir` every output must equal the reference build's byte for byte: checked by hand for an arm64 build under qemu.
- **Fix (Windows): objects, archives and assembly are written in binary mode.** They were opened with `"w"`, so on Windows every
  `\n` became `\r\n` while the archive index kept the offsets of the `\n` text; `archive_read_member` (which also read with
  `"r"`) then read members from the wrong place. `open_output` now uses `"wb"`, the archive reader `"rb"`. On other hosts
  nothing changes.
- **Fix:** `replace_ext` (the default output name, `.vbin` in the ROM definition) took a dot in a Windows directory name
  (`C:\my.games\pong`) for the extension.
- Haiku has `realpath`: `V32CC_HAVE_REALPATH` covers it, so a compiler started through `PATH` finds its headers there too.
- `&&label` (GNU labels as values) now says "label addresses ... are not supported", like `goto *p`, instead of "expected an
  expression". The missing-library message of `--hosted` names the release layout (`library/v32cc/`) and `make libc` (it said
  `make -C src libc`, which does not exist).
- **`--help` fits an 80-column terminal** (it had 47 lines wider than 80). The help entries are now printed through a
  wrapper (`help_entry` in `src/main.c`): the description starts at column 18, or on the next line under a wider option,
  and lines break at a space before column 80, so a new entry cannot widen it again. The same for `v32cpp`, `v32cc1` and
  `v32ld`. Corrected on the way: `-o` gives each stage's own default (standard output for `v32cpp`, `.v32o` for `v32cc1`),
  `v32ld -v` names archive members, `--freestanding` leaves out only the stock headers, `--asm-objects` output is linked
  by `v32asld` (not `v32ld`).
- **Fix: `-MD` at a link now names the `.v32o` and `.v32a` inputs in the rule**, as the man page says and the staged driver
  did; the all-in-one compiler compared the last four characters of each input with the five of `".v32o"`.
- **Robustness audit** (gcc ASan/UBSan over `make check`, `make test`, `make difftest`, the stock compiler's 46 test sources
  and ~760 hostile inputs: truncated sources, deep nesting, huge literals and names, damaged objects, odd command lines).
  Fixed:
  - **`-o` naming an input** (`v32cc a.c -o a.c`, also through `./` or a symlink) overwrote the source before reading it; now
    "output file ... is also an input file".
  - **Global names over ~90 characters** overflowed fixed buffers in `src/gen.c` (`ref_operand`, `mem_str`; stack smashing in
    a release build); `emit` silently cut lines over 2048 characters. Operands are now built at their real length.
  - **Damaged `.v32o` objects** crashed the linker (unchecked fields in `read_object`) or made `--archive` run nearly forever
    (counts trusted past the end of a record); now "record too short" and similar.
  - **No nesting limits**: 10000 nested `(` or `{`, long `if` chains and the like overflowed the stack (which matters more
    for the compiler running on the console). Now "nested too deeply" (limits raised below: 5000 parentheses, 8000 statements).
  - **`#include` depth** was unbounded: a file that includes itself ate all memory. Limit 200.
  - **Nested declarators** were parsed twice per level, so `int (*(*(*...x)[2])[2])[2]` took time and memory doubling with
    each level; the end of the inner declarator is now found by matching parentheses.
  - A **`#line` name over 256 characters** was a use-after-free in `read_linemarker` (its buffer grew in a line's arena).
  - **`#ifdef` / `#ifndef` with no name** crashed `v32cpp` and took the next line's first token in `v32cc`; **`enum {` at the
    end of the file**, **`#include "`** (unterminated), and **a directory as an include, `embedded` file or input** ("out
    of memory" or a bogus size) now give their own diagnostics; array, struct and designator sizes past 2^31 no longer
    overflow `int` (they saturate and fail cleanly).
  - `#embed "f" limit(N) prefix(..) ...` warned "extra token" for its parameters (which worked).
  - **Multi-dimensional `embedded` arrays** (`embedded int[2][3] m = "m.bin";`, as in the stock `Tests/EmbeddedFile.c`)
    are accepted, as by the stock compiler.
  No leaks beyond the arenas the compiler frees at exit; no warnings from clang `-Wall -Wextra`.
- **Man pages** checked against every option parser: `v32cc(1)` FILES lists all five header and library locations (the
  release zip's `include/v32cc` / `library/v32cc` among them), the staged driver does take `--hosted-libc=`, `_Generic`,
  `typeof` and `_Alignas` are accepted, `#texture` / `#sound` / `#title` / `#version` come from v32c++ (not the stock
  compiler), and `#title` / `#version` are not carried in objects; the stage pages list the options they
  accept (`-Wall`, `-Werror=kind`, `-pthread` ...); `v32ld(1)`: an archive can be read from standard input;
  `v32cc-libc(3)` no longer lists as missing headers and functions that exist (`fenv.h`, `wchar.h`, `sinh`, `llabs`,
  `freopen`, ...), and names `sched.h`; the `vircon32-*(3)` pages give the installed header location. docs/TOOLS.md
  names v32as's linker `v32asld`.
- `make version` stamps README.md, NOTES.md and CHANGES.md whatever the old version looked like (it only replaced
  `NNNNNNNN-dev`, so after a release version the next `-dev` would not have been written there).
- `.gitattributes`: LF in every checkout (the scripts run under MSYS2's sh on Windows, and outputs are compared across hosts).
- **Documentation:** README.md rewritten for the release (installing, a first program, how v32cc differs from the stock
  compiler, releases); new docs/USAGE.md, a task-oriented guide; NOTES.md and docs/DESIGN.md record the re-run of the stock
  compiler's own tests (30 of 34 identical; the four differences are not miscompilations) and the self-hosting test (17 of 17);
  docs/ARENA.md: `tests/c/t_libc_arena.c` passes on the console (all four builds).
- Verified for this entry, after all of the above: `make check`; `make test` (242 passed, its tools found without
  arguments); `make difftest` (3 of 3); `make selfhost` (17 of 17); `make realcheck CORPUS=1` (every outcome as expected;
  corpus: 74 same, 0 failures); builds with gcc and clang at `-Werror`, CMake (ctest, staged install), mingw-w64 and
  aarch64 cross-compilers; the smoke test's objects are unchanged on Linux by the portable float writer, and an arm64 build
  under qemu gives byte-identical outputs; the audit's hostile inputs no longer crash.

## 2026-11-24 (version `20261124-dev`; arena allocator, exploration)

- **`<v32arena.h>`, experimental.** An arena allocator over a region the caller supplies: raw bump allocation (no header),
  marks and release, and malloc-style blocks (2 words overhead) whose `free` reclaims the newest block and the freed blocks under
  it, with in-place `realloc` of the newest. Out of memory returns NULL (optional hook); `V32_ARENA_CHECK` poisons freed words and
  detects double and foreign frees. `#define V32ARENA_MALLOC` maps `malloc calloc realloc free` in one file onto
  `v32_arena_current`. The code is in the header (`V32ARENA_IMPLEMENTATION` on a bare cartridge); `libc/arena.c` puts it in the
  four hosted archives. Motivated by v32lua's heap modes for the planned FFI: C needs its own heap, recoverable OOM, and must not
  touch v32lua's `HEAP_POINTER`. `docs/ARENA.md` (also two FFI layout collisions found: v32lua's RAM words 0..2, and the hosted
  heap's default region inside v32lua's heap), `v32-arena(3)`, `tests/c/t_libc_arena.c` (not yet run on the console).
- **`--ffi-c-heap=WORDS`** (link option, also `v32ld`): the linked assembly starts with `;;FFI_MAX_MEM N` (N = `__v32_data_end`)
  and `;;FFI_C_HEAP WORDS`, which v32lua reads when it compiles the Lua side of an FFI cartridge. An error with `-c`,
  `--pic-data`, `--data-after-text` and `--asm-objects`. Test in `tests/linkerr.py`; `v32cc(1)`, `v32ld(1)`. v32lua's answers to
  the FFI questions of `docs/ARENA.md` are recorded in `docs/TOOLS.md`.
- Version `20261124-dev`.

## 2026-11-22 (VH-1, VH-2, VH-5 from v32nix; v32sim's installed tree)

- **`__v32_have_kernel()` accepts a gate in the cartridge (VH-1).** The stack-pointer test stays (inside the user window
  0x100000..0x180000); the cell must now hold any non-zero address outside that window, not only one in 0x1000..0x100000, so
  v32nix's own `syscall()` in the cartridge counts as a kernel. `libc/kernel.c`; `docs/POSIX.md`, `v32cc-libc(3)`.
- **`__v32_data_end` (VH-2).** The link gives `extern int __v32_data_end[];` the address of the first RAM word after every
  global, archive members' included (`ram_end`). It takes no RAM, is `__data_base+N` under `--data-after-text` and a data
  relocation under `--pic-data`, can be kept with `-k`, and a program's own definition of the name wins. Fixed-address
  variables are not counted. In the enhanced syntax it is a `%define` like the other globals, so `v32as -D` moves it, but it
  does not follow another global moved that way. `src/link.c`; test in `tests/linkerr.py`; `v32cc(1)` "Memory model".
- **Every way out ends with `SYS_exit` under a kernel (VH-5).** `_Exit` makes the call when there is a kernel and halts
  otherwise (or when the call returns); `_exit` is now `_Exit`. So `exit` (and returning from `main`), `quick_exit` and `abort`
  end the process instead of stopping the machine. A hosted program that calls `exit` now also links `__v32_have_kernel` and
  `__v32_syscall` (a few dozen words). Test: `tests/c/t_libc_exit_kernel.c` (fake kernel). `docs/POSIX.md`, `v32-main(3)`.
- **Makefile:** `V32SIM_HOME` also looks in `~/.local/lib/v32sim` (v32sim's `make install`, VS-INST-1), before `~/share/v32sim`.
  `make vrun` with an installed tree (no Makefile there) only checks that `tools/oracle/bin/vrun` is present, and needs no `CS=`.

## 2026-11-22 (VI-4 .. VI-12 from v32nix: sockets D80, threads D81)

- **Sockets reach the kernel (VI-4 .. VI-8).** `<sys/syscall.h>`: `SYS_socket` 79 .. `SYS_socketpair` 91 (86 is `SYS_shutdown`, the socket call). `socket bind listen accept connect shutdown getsockname getpeername` are `NOKERNEL(-1)` plus `CALL`; `sendto`, `recvfrom`, `setsockopt` and `getsockopt` pass the address of a block of words (`{ fd, buf, n, flags, addr, len|lenp }`, `{ fd, level, name, value, len|lenp }`). Every length is a word count, and `htons` and friends stay the identity. `send`/`recv` are `sendto`/`recvfrom` with no address; the new `socketpair` fails with `EPROTONOSUPPORT` unless `protocol` is 0. Without a kernel they all fail with `ENOSYS`. `<errno.h>`: `EDESTADDRREQ 89`, `EMSGSIZE 90`, `ENOPROTOOPT 92`, `EPROTONOSUPPORT 93`, `EOPNOTSUPP 95` (= `ENOTSUP`), `EADDRNOTAVAIL 99`, `EISCONN 106`, with `strerror` texts. `<sys/socket.h>`: `SO_TYPE 3`, `SO_ERROR 4`, `SO_KEEPALIVE 9`, `MSG_PEEK 2`, `MSG_DONTWAIT 0x40`, and `SOMAXCONN` 128 -> 8. `<netdb.h>`: `HOST_NOT_FOUND 1`, `TRY_AGAIN 2`, `NO_RECOVERY 3`, `NO_DATA 4`. `gethostbyname` reads `/etc/hosts` (`#` comments, names and aliases compared case-insensitively, `h_name` the line's first name), then accepts a dotted quad, else NULL with `h_errno = HOST_NOT_FOUND`. `h_length` is `sizeof(struct in_addr)` (1), so Molay's `bcopy` copies exactly the address. `gethostname` fails with `ENAMETOOLONG` when the buffer is too small (it truncated). Test: `tests/c/t_libc_net.c`.
- **Threads (VI-9 .. VI-12).** `<sys/syscall.h>`: `SYS_yield` 70, `SYS_thread_create` 92 .. `SYS_futex_wake` 98. New `libc/pthread.c`: `pthread_create join detach exit self equal`, `pthread_attr_*` (detach state, stack size: 4096 words by default, `PTHREAD_STACK_MIN` 256), mutexes (one word, futexes, `no_yield` compare-and-swap), condition variables (`seq` + futex; `pthread_cond_timedwait` in 1/60 s ticks, `ETIMEDOUT`), `pthread_once`, `pthread_sigmask`, and `sched_yield` (new `<sched.h>`). A thread's block and stack are malloc'ed, with a canary at each stack's low end that is checked (`abort`) when the stack is freed. `pthread_join` frees a joined thread's stack; a detached thread's is freed by the next `pthread_create` or `pthread_exit`. The last thread to call `pthread_exit` ends the process with `exit(0)`, so stdio is flushed. **`errno` is per thread:** `#define errno (*__errno())` (`libc/errno.c`): the global `__errno_global` until the first `pthread_create`, then the thread block's word, through `gettid(1)`. **The library locks once a second thread exists** (`__threaded`, `libc/lock.c`, `libc/v32lock.h`): one lock around `malloc free realloc calloc v32_heap_info` (the heap is not trimmed then), a recursive lock in every `FILE` (new field `__lock[3]`) and one for the table of files, and one around curses output (`initscr endwin wrefresh mvcur curs_set`). The `*_unlocked` functions and `scanf`'s reads take none. `fork` in a threaded program frees every lock in the child. This departs from the proposal, which asked for a single stdio lock: with one lock, a thread waiting in `fgets(stdin)` would stop every other thread's output. Not in v1: cancellation, `pthread_key_*`, `pthread_kill`, `sigwait`, mutex attributes, rwlocks, barriers and spin locks. Test: `tests/c/t_libc_thread.c` (bare console, then a fake kernel).
- **Options:** `-pthread`, `-lpthread`, `-lm` and `-lc` are accepted and ignored. `option_stages` knows `--hosted-libc=`, so the staged driver no longer rejects it (a Known limit in NOTES.md).
- `docs/POSIX.md`, `v32cc-libc(3)` and NOTES.md updated.

## 2026-11-21 (VI-1 .. VI-3 from v32nix, D79)

- **FIFOs, `flock` and record locks in the C library.** `<sys/syscall.h>`: `SYS_mkfifo` 77, `SYS_flock` 78. `mkfifo` calls the kernel (it was an `ENOSYS` stub); new `<sys/file.h>` (`LOCK_SH 1`, `LOCK_EX 2`, `LOCK_NB 4`, `LOCK_UN 8`, `flock`); `<fcntl.h>` has `F_RDLCK 0`, `F_WRLCK 1`, `F_UNLCK 2`, `struct flock` (five one-word fields in the order `l_type l_whence l_start l_len l_pid`, all `int`-sized: the kernel reads five words) and `SEEK_SET/SEEK_CUR/SEEK_END` (guarded, so `<unistd.h>` and `<stdio.h>` agree). `fcntl` takes its third argument as `va_arg(ap, void *)` converted to `int`, so `fcntl(fd, F_SETLK, &lk)` and integer arguments both work. `<unistd.h>`: `F_ULOCK 0`, `F_LOCK 1`, `F_TLOCK 2`, `F_TEST 3`, `lockf`, built on `fcntl` (`l_whence` `SEEK_CUR`, `l_start` 0, `l_len` `len`; `F_TEST` is `F_GETLK` and gives -1/`EACCES` if the answer is not `F_UNLCK`; an unknown command is `EINVAL`). Without a kernel `mkfifo`, `flock` and `lockf` fail with `ENOSYS`. `examples/molay/ls2.c` shows `p` for a FIFO. Test: `tests/c/t_libc_ipc.c` (constants, layout, bare failure, fake kernel). `docs/POSIX.md` and `v32cc-libc(3)` updated. No separate man pages: the tree has none for individual libc calls.

## 2026-11-09 (version `20261109-dev`)

- **Macro origins in `-g`**: `;@src` for code that comes from a macro body names the file and line of the use (outermost
  `Token->origin`), not the header line; `-E` (v32cpp) places macro tokens the same way so the staged pipeline stays byte-identical. Test: `tests/debuginfo.py` ("macros: ;@src names the use, never the header").

## 2026-11-08 (version `20261108-dev`)

- **A CMake build** (`CMakeLists.txt`, `cmake/cmake_uninstall.cmake.in`), laid out after v32lua's, alongside the
  Makefile (the two never share products; build in `build-cmake`, not `build`). It builds the compiler, then the four
  `libc*.v32a` archives with it; `-DV32CC_BUILD_STAGES=ON` adds `v32cpp`, `v32cc1`, `v32ld` and `v32cc-driver`.
  Installs as `make sysinstall` does; on Windows (MSYS2/MinGW) under `<Program Files>/Vircon32/v32tools`. `ctest`
  runs the version, coverage, link-error, symlink, man-page and (with the stages) stage/hints/debug-info tests.
- Headers and libraries are also looked for in `include/v32cc` and `library/v32cc` beside the program (the Windows
  install layout, moved).
- **`type=char`** for `char`, `signed char`, `unsigned char` and the 8-bit `__int8` types in `-g` (V32DBG-SPEC lists `char`; v32sim 20261108
  shows the code and the character). `short`, `__int16` and enums stay `int` / `uint`. `tests/debuginfo.py`: 198 checks. Only the `type=` text
  changes, never an instruction.
- `tests/coverage.py`: the `#embed` case names `tests/c/embed_data.bin` relative to the script, not as `/home/claude/v32cc/...` (it failed in any other directory).
- Version `20261108-dev`.

## 2026-11-05 (SC-2, SC-3; version `20261105-dev`)

- **`vrun` is v32sim's now.** `tools/vrun.cpp` and `tools/build-vrun.sh` are gone: `vrun` (same command line and output: `--bios/--cart/--memc/--keys`, `prog.vbin`, `-f -d -a`, `STATUS halted|timeout`) is `v32orun --compat=vrun`, built by v32sim's `tools/oracle/build.sh`. The Makefile looks for it at `$(V32SIM_HOME)/tools/oracle/bin/vrun` (`V32SIM_HOME` defaults to `../v32sim`, `../v32sim-project`, `~/share/v32sim`); `make vrun CS=...` builds v32sim's oracle tools. `VRUN=` still overrides.
- **Headers and libc beside the program, also for a moved install.** v32cc already looked for `inc/` and `../inc/` next to the executable. It now also tries `../Vircon32/v32tools/include/v32cc` (with `hosted/` and `vircon32/`) and, for `--hosted`, `../Vircon32/v32tools/library/v32cc/libc*.v32a`: the layout `make sysinstall` writes, so an install moved to another prefix still works. On Windows the executable's directory comes from `GetModuleFileNameA` and both `/` and `\` separate it (not compiled here). Checked on Linux: `make sysinstall PREFIX=/opt/x DESTDIR=...` moved elsewhere compiles with `<video.h>` and `--hosted`. `make test` needs `vrun`/`assemble` and was not run.
- **Globals in `-g` (SC-2).** One `;@var NAME loc=global_NAME type=T` per kept global, at the top of the program, outside any function
  (`loc=__data_base+N` under `--data-after-text`; none with `--pic-data`). Needs the v32as of 2026-11-05 (a variable outside a function
  lasts to the end of the program; before, the first `;@src -` ended it). A separately compiled object stores the type in an optional
  `dbgtype` record (flag `g`; docs/OBJECT-FORMAT.md); objects without it still link.
- **Struct members (SC-3).** `type=struct:TAG:WORDS{x:int@0;y:int@1}` (union likewise; nested aggregates spelled out to depth 6, anonymous
  members flattened). The `struct:TAG:WORDS` prefix is unchanged, so a reader that stops at `{` still sees the old type.
- **SC-4** is answered by v32as (`NAME.vbin.sym`). **SC-5** (macro origins) stays a known limit. **SC-1** was done on 2026-11-04.
- `make version [V=... VDATE=...]` stamps the version everywhere it is written (the header, the man pages, README / NOTES / CHANGES lines);
  `make showversion` prints it. `install` and `sysinstall` were already there.
- `tests/debuginfo.py` skips the `# lang c` first line that v32as 20261105 writes to `.debug` / `.vars` (it failed on it), checks globals
  and struct members (193 checks).

## 2026-11-04 (release audit)

`-g` writes `;@src -` after the last instruction of every C function, so `v32as -g` ends a function's `;@var`/`;@scope` ranges there and
no longer at the end of the program (`NAME.vbin.vars`); `docs/DEBUG.md` documents it and `#line N "file"` as the way to hand a front end's
own file and line through `-g`; regression test in `tests/debuginfo.py` (`tests/debug_ranges.c`).

Language: `_Generic`, `__builtin_types_compatible_p`, `typeof` family, `_Alignas` (ignored), `_Atomic(T)`, `[[attributes]]`,
`nullptr`, `constexpr` (integers), digit separators, `u8`/`u`/`U` literals, `enum E : type`, `__VA_OPT__`, `_Pragma`, `__has_include`,
`__STDC_NO_COMPLEX__/VLA/THREADS__`; new headers `stdalign.h stdnoreturn.h iso646.h uchar.h`; fixes: `# ## #` pasting, unsigned `#if`
arithmetic, float-literal casts, `L"..."` decodes UTF-8 to code points.
Library: C99 `<math.h>` completed (and `cos tan asin exp hypot round atan2` rewritten for accuracy), `<float.h>` completed, `<inttypes.h>`
functions, `llabs lldiv mblen mbtowc wctomb mbstowcs wcstombs strtold aligned_alloc quick_exit strxfrm freopen timespec_get`,
new `<wchar.h> <wctype.h> <fenv.h>`. Docs: man pages (`man/`), `docs/CONFORMANCE.md`, `tests/coverage.py`, `--help` cleaned of duplicates.

## 2026-11-02 (v32nix's VC-1 / VC-3)

Curses is split into `libc/curses.c` (windows, mode calls, `refresh()` from a signal handler is queued)
over a back end: `curses_term.c` (v32term, the bare cartridge) or `curses_tty.c` (escape sequences on fd 1, termios on fd 0: ECHO off,
cbreak/raw/nl, `nodelay`/`halfdelay` by `poll`, `keypad` decoding, `FIONREAD` for a bare ESC).  A second library flavour,
`bin/lib/libc-v32nix.v32a` (+ `-std`), has `curses_tty.o` and no `term.o`; `--hosted-libc=v32nix` links it.  `raw cbreak echo nl keypad
nodelay halfdelay curs_set ...` are functions now, not macros.  stdio flushes all output before a blocking read from any tty.

## 2026-10-27 (for v32nix's on-system toolchain, its D44-D46)

`--data-after-text`; `V32A 2` archives (an index, objects cut into the
pieces that link alone, members read on demand) and a linker that keeps function text packed and releases its scratch; `malloc` over
`sbrk` under a kernel; `#line`; `<getopt.h>` (`getopt_long`), `realpath`, `truncf`, `roundf`, `int_least*_t`; the lazy predefined
macros and the `read_linemarker` fix (2026-10-26).  Linked hello world on the console: the link's peak 963 K -> 111 K words.

## 2026-10-25 (the stages; the date is the one in docs/STAGES.md)

Stages (docs/STAGES.md, v32nix's VS-1..6): `make stages` builds v32cpp / v32cc1 / v32ld from the same sources, `make driver` a v32cc that runs them as
processes; `-E` writes `# line "file"` markers, `-` is stdin and `-o -` stdout, `--stats` prints memory use. `make stagetest` (part of `make check`): pipe objects are
byte-identical to direct ones for tests/c. Measured: the image splits well (~41K / ~95K / ~64K words) but heap, not image, limits a kernel file (tokens are never freed).
[Later: docs/MEMORY.md, VM-1 .. VM-9, made the stages streaming and region-based.]

## 2026-10-24 and earlier (the status snapshot of that date)

Done: the full C front end (stock Vircon dialect + standard C + GNU bits + #embed), whole-program linking
and separate compilation (`-c`, .v32o, `--archive` .v32a; docs/OBJECT-FORMAT.md), stock-ABI codegen,
`--asm-syntax` (default enhanced: v32as .local labels and label+N; `--standard`: stock `assemble`),
link errors with file:line, warning kinds (--warn-error=kind, -Wkind, -Wno-kind, --list-warnings), --yield-points[=N],
attributes (naked/used/no_yield/noreturn take effect; noinline is accepted),
asm {sym}/{&sym}/mov Rn,{&local} (several per line), __builtin_frame/return_address(0), -g (.debug CSV;
`v32as --map` makes the C-line file for v32sim), #texture/#sound + --rom-xml, __atomic_*/__sync_*/
<stdatomic.h>, jump tables, unsigned<->float, register spilling (any expression: a node that does not fit in the registers left saves the live ones and runs from R0), main(argc,argv) via
v32_main_args and v32_main_exit, ROM const data, unsigned div/mod.
The stock Vircon32 headers ship unmodified in inc/vircon32 (default include path, BSD 3-clause); pointers follow
the stock null convention (NULL is -1, a pointer is true when not NULL; `--null 0` for ISO).
`--hosted`: an ISO C library (libc/, inc/hosted/, built into lib/libc*.v32a by `make -C src` [now `make` in the top directory, into bin/lib]): string, ctype,
stdlib (next-fit malloc, strtod, qsort), stdio (memory files, stdout/stdin hooks, exact float printf), math, time,
setjmp, assert, errno, scanf; and, for programs on the console, the v32term terminal + gamepad + on-screen keyboard
(`v32_stdio_terminal()`), curses, memory-card files behind stdio (`v32_card_use`, via the `v32_set_store` hook), stat/unistd/signal
stubs (now a full POSIX layer for Molay's programs: docs/POSIX.md, examples/molay, tests/molay.py, `%a`), `#title`/`#version` (tests: t_libc_curses/scanf/store, tests/card.py; tests/rogue.py builds and plays v32cxx's Rogue demo).
Self-hosting: v32cc built by v32cc runs on the console and compiles its own sources to byte-identical objects, and links them with the C library (`tests/selfhost.py --link`; ~954K words of assembly, streamed through `v32_file_sink` into RAM above the heap) -- also byte-identical. The console is run by
(tests/selfhost.py, 14 files in ~10 s). docs/DESIGN.md describes the compiler.
Tests: self-check programs (+ sep_link/multi_link, libc) each whole/separate/enhanced/cartridge (118 builds),
stock-dialect differential tests (tests/stock) and the stock compiler's own Tests (30/34 identical, 4 known
differences), tests/linkerr.py, tools/nixcheck.py (v32nix: kernel, user programs, 14 tests + tests/bios).

The to-do list of that snapshot is the starting point of the list in NOTES.md:

* streaming v32cpp and a v32cc1 that frees a function's tokens (the heap for src/fs.c is ~hundreds of K words) [largely done: docs/MEMORY.md]
* (v32nix's proposals P-C9 --warn-error=kind and P-C1 --yield-points are done; P-C5 --origin was declined upstream)
* peephole optimisation belongs in the separate `v32opt` tool (the generated build scripts call it when it is on the PATH, producing bin/NAMEOpt.v32 as well)
* real 64-bit long long; truncating plain char/short (they are whole words on purpose)
