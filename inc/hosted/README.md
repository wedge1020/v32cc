# C library headers (`--hosted`)

With `--hosted` these headers are searched before the stock Vircon32 ones, and `libc.v32a` (built from `../../libc`)
is linked. Everything is counted in 32-bit words: `char` is a word, `sizeof(int)` is 1, `double` is a 32-bit float,
`long long` is 32 bits. `NULL` is 0 with `--hosted` (unless `--null` says otherwise). Output goes through a hook
(`v32_set_stdout`) and files live in memory (see `stdio.h`), because the console has neither a terminal nor a file system:
the environment that runs the program (an operating system such as v32nix, or a test harness) connects them.

Also provided (see `docs/CONFORMANCE.md`): `<wchar.h>` and `<wctype.h>` (one-word characters, C locale, no wide stdio), `<fenv.h>` (a stub: round-to-nearest only) and the C99 `<math.h>`/`<inttypes.h>` additions.

## On the console itself

Programs that run on the console (rather than under an operating system) can use these, each linked only when used:

| Header | What | Source |
|---|---|---|
| `<v32term.h>` | an 80x24 text terminal drawn with the BIOS font (8x15 cells, 12 ink colours, reverse video, shade blocks), a gamepad (`v32pad_*`) and an on-screen keyboard; `v32_stdio_terminal()` connects stdout/stderr/stdin to it (stdin a line at a time, with echo and backspace) | `libc/term.c` |
| `<curses.h>` | classic curses: windows, subwindows, `box`, `printw`, `getch`, `standout`; the mode calls (`raw cbreak echo nl keypad nodelay halfdelay curs_set ...`) are functions. On this terminal colour goes through `curses_ink_hook`. Under v32nix the same windows draw through escape sequences on a tty (see below) | `libc/curses.c` over `curses_term.c` or `curses_tty.c` |
| `<v32card.h>` | files on the memory card: `v32_card_use("SIGNATURE")` and then `fopen`/`fclose`/`fflush`/`rewind`/`remove`/`rename`/`stat` work on it | `libc/card.c` and the `v32_set_store` hook of `stdio.c` |
| POSIX: `<unistd.h> <fcntl.h> <sys/stat.h> <sys/wait.h> <signal.h> <termios.h> <dirent.h> <pwd.h> <grp.h> <utmp.h> <sys/time.h> <sys/select.h> <poll.h> <sys/socket.h> <pthread.h> ...` | the calls of a systems-programming course (Molay): system calls through the kernel's gate when there is one (v32nix), stdio on file descriptors, `environ/getenv/setenv`, `getopt`, `strftime`; without a kernel they fall back on the memory files or fail with `ENOSYS` (see [docs/POSIX.md](../../docs/POSIX.md)) | `libc/posix.c kernel.c env.c getopt.c dirent.c pwd.c utmp.c misc.c` |
| `<stdio.h>` | `scanf`, `fscanf`, `sscanf` and the `v` forms (`%d %i %u %o %x %c %s %[set] %f %e %g %n %%`, widths, `*`) | `libc/scanf.c` |

When a program ends (`exit`, or returning from `main`) with `v32_stdio_terminal()` in use, the terminal shows
`v32_exit_prompt` and waits for START, then the cartridge starts over (`v32_restart`); `v32_exit_hook(status)` runs first.
Set `v32_exit_prompt = NULL` to skip all of that.

### Library flavours

| archive | for | curses draws on | has `term.o` |
|---|---|---|---|
| `libc.v32a`, `libc-std.v32a` | the bare console (V32DOS, cartridges) | the `v32term` screen, keys from the gamepad and on-screen keyboard (`libc/curses_term.c`) | yes |
| `libc-v32nix.v32a`, `libc-v32nix-std.v32a` | programs run by the v32nix kernel; `--hosted-libc=v32nix` | file descriptors 0 and 1: `ESC[y;xH`, `ESC[2J`, `ESC[7m`, ... out, termios in; `keypad` decodes arrow and function keys (`libc/curses_tty.c`) | no |

The windows and the mode flags are common (`libc/curses.c`); a back end is the small interface in `libc/curses_be.h`. A `refresh()` called
from a signal handler is queued and done by the outer one. On the tty back end stdio flushes all output before a blocking read from any terminal.
Details: [docs/POSIX.md](../../docs/POSIX.md), "Curses on v32nix".

The terminal, curses and the card code came from v32cxx's `libc/` (written for its Rogue port); v32cxx's own copy can now
go: `tests/rogue.py` builds that demo with v32cc.
