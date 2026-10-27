# The C library for a systems-programming course (Molay and v32nix)

`--hosted` gives an ISO C library (`docs/DESIGN.md` section 7, `inc/hosted/README.md`).  This document is about the
rest: the POSIX layer that lets the programs of Bruce Molay's *Understanding UNIX/Linux Programming* run on v32nix, how it
reaches the kernel, and what the kernel is expected to do for it.  The library side is done and tested against a fake
kernel (`tests/c/t_libc_posix.c`); every program in `examples/molay/` compiles and links (`tests/molay.py`).

## 1. How the library reaches the kernel

`libc/kernel.c` is the one place that knows.  A call is `__v32_syscall(n, a, b, c)`: up to three arguments, every argument
and result one word; a call that needs more takes a pointer to a block (`select`).

* Under v32nix: the gate.  The kernel leaves its address in the cell `UGATE_CELL` (0x3FFFC1, ARCHITECTURE.md D22); the call
  pushes the three arguments and the number and CALLs it, the result is in R0.  This is exactly `user/usys.c` there.
* Without a kernel (a bare cartridge): `__v32_have_kernel()` is false.  (It is true when the cell holds an address in the
  kernel's part of RAM, below 0x100000, *and* the stack pointer is inside the user window, 0x100000 to 0x180000: the cell
  alone proves nothing, since on a bare console it lies in the stack's reach and the BIOS leaves data there.)  Then the POSIX functions fall back
  on what the C library has: `write(1|2)` and `read(0)` use the stdout/stdin hooks, `unlink/stat/access` the memory files
  (and the memory card, `v32_card_use`), `signal/raise/kill(getpid())` stay inside the program, `getpid()` is 1; `open`,
  `fork`, `exec`, `pipe`, `tcgetattr`... fail with `ENOSYS`.
* A test (or another kernel) installs its own handler with `v32_set_syscall(fn)`.

`<sys/syscall.h>` holds the numbers.  1..23 are v32nix's today; 24..69 are what the library would like to find.  A kernel
that numbers them differently only edits that header.

### Results and errno

A negative result means failure.  `-errno` (a small negative number, the values in `<errno.h>`, which are Linux's) sets
`errno` to it; a plain `-1` (what xv6 returns) gets a default that fits the call (`ENOENT` for `open`, `EBADF` for
descriptors, `ECHILD` for `wait`, `ESRCH` for `kill`, ...).  So an unmodified xv6-style kernel already gives usable
`perror` output, and a kernel that returns `-ENOENT` etc. gives exact ones.

### Status words

`waitpid(pid, &status, options)` reports a full word: exit code in bits 8..15, terminating signal in bits 0..6
(`WIFEXITED`, `WEXITSTATUS`, ... in `<sys/wait.h>` are Linux's).  `wait(&status)` (the old call) may report just the exit
code, as xv6 does: a value below 256 is shifted into place.

## 2. What the kernel is asked for

Everything v32nix has today (`fork exit wait pipe read kill exec fstat chdir dup getpid sbrk sleep uptime open write mknod
unlink link mkdir close`) works as it is; these are the changes and additions (CURRICULUM.md there has the chapter map):

| Call | What the library passes / expects |
|---|---|
| `open(path, flags, mode)` | flags are Linux's `O_*` (`<fcntl.h>`); a third argument, the mode for `O_CREAT` |
| `mkdir(path, mode)`, `kill(pid, sig)`, `exec(path, argv, envp)` | one more argument than xv6's; xv6 can ignore it |
| `lseek(fd, off, whence)` | offsets in words; `ESPIPE` on a pipe or terminal |
| `dup2`, `getppid`, `rename`, `rmdir`, `getcwd(buf, size)`, `access(path, mode)`, `umask`, `chmod`, `chown`, `utime`, `symlink`, `readlink`, `truncate`, `ftruncate`, `fsync` | as POSIX |
| `stat`, `lstat`, `fstat` | fill `struct stat` of `<sys/stat.h>`: `st_dev st_ino st_mode st_nlink st_uid st_gid st_rdev st_size st_atime st_mtime st_ctime st_blksize st_blocks`, one word each; `st_mode` has the `S_IF*` bits and the permission bits |
| `waitpid(pid, &status, options)` | `pid` -1 = any child, `WNOHANG` = 1 |
| `fcntl(fd, cmd, arg)` | `F_DUPFD F_GETFD F_SETFD F_GETFL F_SETFL`; `O_NONBLOCK` makes `read` on a terminal return -`EAGAIN` instead of waiting (play_again needs it) |
| `ioctl(fd, req, arg)` | `TCGETS`, `TCSETS(W/F)` with `struct termios` of `<termios.h>`, `TCFLSH`, `TIOCGWINSZ`; `ENOTTY` for anything that is not a terminal (this is how `isatty` knows) |
| `time`, `gettimeofday(struct timeval *)`, `times` | seconds since 1970 (the RTC, P-E5 there) |
| `alarm(seconds)`, `setitimer`, `getitimer`, `pause`, `sigaction`, `sigprocmask`, `sigpending`, `sigsuspend`, `sigreturn` | signals 1..31, a set is one word; `struct sigaction` is `{handler, mask, flags, restorer}`; the kernel pushes a frame, calls `handler(sig)` and arranges for it to return to `sa_restorer`, which calls `sigreturn`.  The library sets `sa_restorer` itself.  `SIGALRM` granularity is a frame (1/60 s).  `^C` on the console should deliver `SIGINT` to the foreground process |
| `select(int *block)`, `poll(fds, n, ms)` | block = `{nfds, readfds*, writefds*, exceptfds*, timeout*}`; an `fd_set` is one word |
| `getuid geteuid getgid getegid setuid setgid`, `getpgrp setpgid setsid`, `nice`, `uname(struct utsname *)` | as POSIX |

Further things the library reads rather than calls:

* directories are read with `read`: a file of 32-word entries (inode number, 30 characters of name, a spare word), as xv6's
  (`libc/dirent.c`); `fstat` must say `S_IFDIR` for them;
* the text files `/etc/passwd` and `/etc/group` (`libc/pwd.c`) and the record file `/var/run/utmp`, written by `login`
  and read by `who` (`libc/utmp.c`, `struct utmp` of `<utmp.h>` has Linux's field names);
* the environment: `exec`'s third argument is passed to the new program; until the kernel tells the program where it
  left the block, `environ` is empty (`v32_set_environ(envp)` is the hook for the start-up code).

### stdio on descriptors

With a kernel, `fopen` is `open`, and a stream is a buffered descriptor (`libc/stdio.c`): 256-word buffer; stdout is
line-buffered when `ioctl(TCGETS)` succeeds on it, fully buffered otherwise; stderr is not buffered; a read from stdin
first flushes stdout; buffers are flushed at `exit`, `fflush`, `fclose`, a seek and before a read on a stream that was
written.  `fileno`, `fdopen`, `popen/pclose` (`fork` + `exec /bin/sh -c`), `getline`, `dprintf`, `tmpfile`, `fseeko` work.
A program that sets `v32_set_stdout`/`v32_set_stdin` keeps its hooks; the memory-card store (`v32_card_use`) wins over the
kernel for `fopen`.

## 3. Molay's chapters

(The chapter list is v32nix's recollection in CURRICULUM.md; the programs in `examples/molay/` are written for this
document in the style of the book, not copies.)

| Topic | Programs | Library | Needs from the kernel |
|---|---|---|---|
| Intro, `who`, `cp` | `who1.c cp1.c` | `open read write close creat perror ctime utmp.h` | `open` flags/mode, `-errno`, the RTC, a `utmp` file |
| Users and files | `ls2.c` | `getpwuid getgrgid getpwnam` over `/etc/passwd` and `/etc/group` | uid/gid/mode in the inode, `stat` |
| Directories | `ls2.c spwd.c` | `opendir readdir closedir scandir alphasort stat` | `st_ino`, `S_IFDIR`, `chdir("..")` |
| File systems | `spwd.c` | `getcwd chdir mkdir rmdir link unlink rename` | those calls |
| Terminals | `stty_lite.c more01.c` | `termios.h tcgetattr tcsetattr cfmakeraw ioctl TIOCGWINSZ` | `ioctl` on the console, `/dev/tty` |
| Programming for humans | `play_again.c` | `fcntl signal alarm sleep tcsetattr` | non-blocking reads, signals |
| Signals | `sigdemo.c` | `sigaction sigprocmask sigset ops pause kill raise strsignal psignal` | the signal frame, `^C` |
| Timers, curses | `ticker.c bounce.c` | `setitimer curses napms signal` | `setitimer`; **curses**: see below |
| Processes, shells | `smsh.c env_demo.c` | `fork exec* execvp (PATH) wait waitpid system environ getenv setenv putenv getopt` | `fork exec wait` (exist), env block |
| Redirection, pipes | `pipedemo.c` | `pipe dup dup2 popen pclose` | `dup2` |
| Sockets | `timeclnt.c` | headers and stubs: every call fails with `ENOSYS` | out of scope for the first kernel |
| Threads | `threads.c` | `pthread.h`: mutexes work, `pthread_create` fails with `EAGAIN` | out of scope |
| `select`, `poll`, ioctl | `select_demo.c` | `select poll FD_*` | `select`, `poll` |

**Curses on v32nix.** `libc/curses.c` draws through `v32term`, which paints the screen directly: right for a cartridge
without an operating system, wrong under a kernel that owns the console.  For v32nix the same curses needs a terminal back
end that writes to the tty (cursor-addressing escape sequences, or a `TIOCSWINSZ`-style ioctl set the console driver
understands).  The curses layer keeps its own cell grid, so only `v32term_set/flush` has to be replaced; this is the one
piece of library work that waits for the kernel's console design.

## 4. Inventory of what the library has

ISO C: `assert ctype errno float limits math setjmp signal stdarg stdbool stddef stdint stdio stdlib string time` (and
`inttypes locale`).  `stdio` has the whole printf family (`%a` too) and scanf family; `time` has `strftime ctime asctime
gmtime localtime mktime`; no time zones (UTC); `long long` and `double` are 32 bits.

POSIX: `unistd fcntl dirent pwd grp utmp termios signal sys/types sys/stat sys/wait sys/time sys/times sys/select
sys/ioctl sys/utsname sys/param sys/socket sys/un netinet/in arpa/inet netdb poll pthread strings libgen utime`.

Console extras: `v32term curses v32card`.

`getopt_long`/`getopt_long_only` (`<getopt.h>`, no permutation), `realpath` (a kernel without `getcwd` leaves a relative name relative,
normalized), `truncf`/`roundf` and the `int_least*_t`/`int_fast*_t` types were added for v32as on v32nix (2026-10-27). Under a kernel,
`malloc` takes its heap from `sbrk` as it needs it, unless `v32_set_heap` set a region.

**Not provided** (so far): `regex.h`, `glob.h`/`fnmatch.h`, wide characters (`wchar.h`, `wctype.h`), `dlfcn`,
System V IPC (`shmget msgget semget`), `mmap`, `syslog`, `ftw/nftw`, `hsearch`, `langinfo`, `iconv`, `fenv`, `complex`,
real sockets and threads.

## 5. Tests

* `tests/c/t_libc_posix.c`: a fake kernel (descriptors, files, a terminal, directories, processes, signals) behind
  `v32_set_syscall`; 100 checks over stdio on descriptors, `exec*`, `system`, `popen`, `wait`, signals, termios, time
  formatting, the user databases, `utmp`, `getopt`, the environment and the string additions.
* `tests/c/t_libc_posix_bare.c`: the same calls with no kernel.
* `tests/c/t_libc_hexfloat.c`: `%a`.
* `tests/molay.py`: the example programs compile, link and assemble.
