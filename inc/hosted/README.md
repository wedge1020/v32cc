# ISO C library headers (`--hosted`)

With `--hosted` these headers are searched before the stock Vircon32 ones, and `libc.v32a` (built from `../../libc`)
is linked. Everything is counted in 32-bit words: `char` is a word, `sizeof(int)` is 1, `double` is a 32-bit float,
`long long` is 32 bits. `NULL` is 0 with `--hosted` (unless `--null` says otherwise). Output goes through a hook
(`v32_set_stdout`) and files live in memory (see `stdio.h`), because the console has neither a terminal nor a file system:
the environment that runs the program (an operating system such as v32nix, or a test harness) connects them.

## On the console itself

Programs that run on the console (rather than under an operating system) can use these, each linked only when used:

| Header | What | Source |
|---|---|---|
| `<v32term.h>` | an 80x24 text terminal drawn with the BIOS font (8x15 cells, 12 ink colours, reverse video, shade blocks), a gamepad (`v32pad_*`) and an on-screen keyboard; `v32_stdio_terminal()` connects stdout/stderr/stdin to it (stdin a line at a time, with echo and backspace) | `libc/term.c` |
| `<curses.h>` | classic curses on that terminal: windows, subwindows, `box`, `printw`, `getch`, `standout`, colour through `curses_ink_hook` | `libc/curses.c` |
| `<v32card.h>` | files on the memory card: `v32_card_use("SIGNATURE")` and then `fopen`/`fclose`/`fflush`/`rewind`/`remove`/`rename`/`stat` work on it | `libc/card.c` and the `v32_set_store` hook of `stdio.c` |
| POSIX: `<unistd.h> <fcntl.h> <sys/stat.h> <sys/wait.h> <signal.h> <termios.h> <dirent.h> <pwd.h> <grp.h> <utmp.h> <sys/time.h> <sys/select.h> <poll.h> <sys/socket.h> <pthread.h> ...` | the calls of a systems-programming course (Molay): system calls through the kernel's gate when there is one (v32nix), stdio on file descriptors, `environ/getenv/setenv`, `getopt`, `strftime`; without a kernel they fall back on the memory files or fail with `ENOSYS` (see [docs/POSIX.md](../../docs/POSIX.md)) | `libc/posix.c kernel.c env.c getopt.c dirent.c pwd.c utmp.c misc.c` |
| `<stdio.h>` | `scanf`, `fscanf`, `sscanf` and the `v` forms (`%d %i %u %o %x %c %s %[set] %f %e %g %n %%`, widths, `*`) | `libc/scanf.c` |

When a program ends (`exit`, or returning from `main`) with `v32_stdio_terminal()` in use, the terminal shows
`v32_exit_prompt` and waits for START, then the cartridge starts over (`v32_restart`); `v32_exit_hook(status)` runs first.
Set `v32_exit_prompt = NULL` to skip all of that.

The terminal, curses and the card code came from v32cxx's `libc/` (written for its Rogue port); v32cxx's own copy can now
go: `tests/rogue.py` builds that demo with v32cc.
