# The C library for a systems-programming course (Molay and v32nix)

`--hosted` gives a C library (`docs/DESIGN.md` section 7, `inc/hosted/README.md`).  This document is about the
rest: the POSIX layer that lets the programs of Bruce Molay's *Understanding UNIX/Linux Programming* run on v32nix, how it
reaches the kernel, and what the kernel is expected to do for it.  The library side is done and tested against a fake
kernel (`tests/c/t_libc_posix.c`); every program in `examples/molay/` compiles and links (`tests/molay.py`).  Documents named here without a path
(`ARCHITECTURE.md`, `CURRICULUM.md`, `docs/V32CC-PROPOSAL-CURSES.md`, `user/usys.c`, `inc/memlayout.h`) are v32nix's and are not in this tree.

## 1. How the library reaches the kernel

`libc/kernel.c` is the one place that knows.  A call is `__v32_syscall(n, a, b, c)`: up to three arguments, every argument
and result one word; a call that needs more takes a pointer to a block (`select`).

* Under v32nix: the gate.  The kernel leaves its address in the cell `UGATE_CELL` (0x3FFFC1, ARCHITECTURE.md D22); the call
  pushes the three arguments and the number and CALLs it, the result is in R0.  This is exactly `user/usys.c` there.
* Without a kernel (a bare cartridge): `__v32_have_kernel()` is false.  (It is true when the stack pointer is inside the user
  window, 0x100000 to 0x180000, *and* the cell holds a non-zero address outside that window: in the kernel's RAM, or in the
  cartridge, where v32nix's own `syscall()` is (VH-1). The cell alone proves nothing, since on a bare console it lies in the
  stack's reach and the BIOS leaves data there; the stack of a bare console is at the top of RAM.)  Then the POSIX functions fall back
  on what the C library has: `write(1|2)` and `read(0)` use the stdout/stdin hooks, `unlink/stat/access` the memory files
  (and the memory card, `v32_card_use`), `signal/raise/kill(getpid())` stay inside the program, `getpid()` is 1; `open`,
  `fork`, `exec`, `pipe`, `tcgetattr`... fail with `ENOSYS`.
* A test (or another kernel) installs its own handler with `v32_set_syscall(fn)`.
* Ending the process: `_Exit` (and `_exit`, the same function) makes `SYS_exit` with the status when there is a kernel, and
  halts otherwise or if the call comes back. `exit` (and so returning from `main`, through `v32_main_exit`) runs the `atexit`
  handlers and then `_Exit`; `quick_exit` runs the `at_quick_exit` handlers, `abort` is `_Exit(134)` (VH-5; until 2026-11-22
  `exit` halted the machine under a kernel too).

`<sys/syscall.h>` holds the numbers.  1..23 are v32nix's today; 24..74 are what the library would like to find.  A kernel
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
| `fcntl(fd, cmd, arg)` | `F_DUPFD F_GETFD F_SETFD F_GETFL F_SETFL`; `O_NONBLOCK` makes `read` on a terminal return -`EAGAIN` instead of waiting (play_again needs it); `F_GETLK` 5, `F_SETLK` 6, `F_SETLKW` 7: `arg` is the address of a `struct flock` of `<fcntl.h>` (five words: `l_type l_whence l_start l_len l_pid`, all in words), results 0 or `-EAGAIN -EINTR -EDEADLK -ENOLCK -EBADF -EINVAL -EFAULT` |
| `fcntl` `F_SETOWN` 8, `F_GETOWN` 9, `O_ASYNC` 020000; `SIGIO` 29 | v32nix D97: `F_SETOWN`'s `arg` is a pid or minus a process group; `F_GETOWN`'s `arg` is the address of an int that receives it. With `O_ASYNC`, input arriving on a terminal, pipe, FIFO or socket sends the owner `SIGIO`. `<aio.h>` needs no call of its own: threads |
| `mkfifo(path, mode)` (77), `flock(fd, op)` (78) | v32nix D79: `-EEXIST -EACCES -ENOENT -ENOTDIR -EROFS -ENOSPC` / `-EAGAIN -EINTR -EBADF -EINVAL -ENOLCK`; `LOCK_SH 1 LOCK_EX 2 LOCK_NB 4 LOCK_UN 8` in `<sys/file.h>`. Without a kernel both fail with `ENOSYS` |
| `lockf(fd, cmd, len)` | no call of its own: the library builds it on `fcntl` record locks (`F_LOCK` = `F_SETLKW`, `F_TLOCK` = `F_SETLK`, `F_ULOCK` = `F_SETLK` with `F_UNLCK`, `F_TEST` = `F_GETLK`; `l_whence` `SEEK_CUR`, `l_start` 0, `l_len` `len`) |
| `ioctl(fd, req, arg)` | `TCGETS`, `TCSETS(W/F)` with `struct termios` of `<termios.h>`, `TCFLSH`, `TIOCGWINSZ`; `ENOTTY` for anything that is not a terminal (this is how `isatty` knows) |
| `time`, `gettimeofday(struct timeval *)`, `times` | seconds since 1970 (the RTC, P-E5 there) |
| `alarm(seconds)`, `setitimer`, `getitimer`, `pause`, `sigaction`, `sigprocmask`, `sigpending`, `sigsuspend`, `sigreturn` | signals 1..31, a set is one word; `struct sigaction` is `{handler, mask, flags, restorer}`; the kernel pushes a frame, calls `handler(sig)` and arranges for it to return to `sa_restorer`, which calls `sigreturn`.  The library sets `sa_restorer` itself.  `SIGALRM` granularity is a frame (1/60 s).  `^C` on the console should deliver `SIGINT` to the foreground process |
| `select(int *block)`, `poll(fds, n, ms)` | block = `{nfds, readfds*, writefds*, exceptfds*, timeout*}`; an `fd_set` is one word |
| `getuid geteuid getgid getegid setuid setgid`, `getpgrp setpgid setsid`, `nice`, `uname(struct utsname *)` | as POSIX |
| `shmget(key, size, flags)` (100), `shmat(id, addr, flags)` (101), `shmdt(addr)` (102), `shmctl(id, cmd, buf)` (103) | v32nix D94: System V shared memory; sizes in words; `addr` 0 or the segment's one address; `shmat` returns the address; `struct shmid_ds` of `<sys/shm.h>`, a word per member |
| `msgget(key, flags)` (107), `msgsnd(int *block)` (108), `msgrcv(int *block)` (109), `msgctl(id, cmd, buf)` (110) | v32nix D95: System V message queues; sizes are words of text, not counting `mtype`; blocks = `{msqid, msgp, msgsz, msgflg}` and `{msqid, msgp, msgsz, msgtyp, msgflg}`; `msgrcv` returns the words received; `-ENOMSG`, `-EIDRM` |
| `semget(key, n, flags)` (104), `semop(id, struct sembuf *, n)` (105), `semctl(int *block)` (106) | v32nix D94: semaphore sets, all-or-nothing `semop`, `IPC_NOWAIT`, `SEM_UNDO`, `-EIDRM` when the set is removed; block = `{semid, semnum, cmd, arg}`, where `arg` is the one word of the caller's `union semun`.  `ftok` has no call of its own (it uses `stat`) |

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
| Sockets | `timeclnt.c` | `socket bind listen accept connect send* recv* shutdown get/setsockopt getsockname getpeername socketpair gethostbyname` | v32nix: `AF_UNIX` and loopback `AF_INET` (calls 79-91); bare console: `ENOSYS` |
| System V IPC | (v32nix: `/usr/share/cc/shm_*.c sem*.c`) | `ftok msgget msgsnd msgrcv msgctl shmget shmat shmdt shmctl semget semop semctl` | v32nix: calls 100-110; bare console: `ENOSYS` |
| Threads | `threads.c` | `pthread.h` (`create join detach exit self equal`, attributes, mutexes, condition variables with `timedwait`, `once`, `sigmask`), `sched_yield` | v32nix: calls 92-98 (`libc/pthread.c`; `errno` per thread, a lock around `malloc`, one per `FILE`, one around curses); bare console: `pthread_create` fails with `EAGAIN` |
| `select`, `poll`, ioctl | `select_demo.c` | `select poll FD_*` | `select`, `poll` |

**Curses on v32nix** (v32nix's VC-1; docs/V32CC-PROPOSAL-CURSES.md there).  `libc/curses.c` is the windows and the
mode calls, over a back end (`libc/curses_be.h`): `curses_term.c` draws on the `v32term` screen (a bare cartridge, `libc.v32a`
and `libc-std.v32a`), `curses_tty.c` writes cursor-addressing escape sequences to descriptor 1 and reads descriptor 0 through
termios (`libc-v32nix.v32a`, `libc-v32nix-std.v32a`: the same library without `term.o` and `curses_term.o`; no runtime switch).
v32nix installs its flavour as `/usr/lib/libc.v32a`; to link against it here, `--hosted-libc=v32nix`.

* Output: `ESC[y;xH`, `ESC[2J`, `ESC[0m`, `ESC[7m`, `ESC[?25l/h` and the characters, nothing else.  A refresh diffs the windows
  against a copy of the screen (`LINES*COLS` from `TIOCGWINSZ`, 24x80 if the ioctl fails) and writes the changed runs in one
  `write` (more only when more than 1024 words change); unchanged cells less than five apart are written again instead of moving the
  cursor.  Colour is dropped; `A_REVERSE` is sent as `ESC[7m` and has no visible effect on the v32nix console in v1.
* A refresh requested while another is under way (a `SIGALRM` handler: Molay's `bounce`) is queued and done by the outer one.
* Input: `getch` retries `read` on `EINTR`; `ERR` for the end of the input, for `nodelay` with nothing waiting and for a `halfdelay`
  time-out (a signal also ends that wait).  Waiting is `poll` (timeouts in ms); no `VMIN 0`/`O_NONBLOCK` is used.  With `keypad(TRUE)`
  `ESC [ A..D H F n~` and `ESC O P..S` become `KEY_UP KEY_DOWN KEY_RIGHT KEY_LEFT KEY_HOME KEY_END KEY_IC KEY_DC KEY_PPAGE KEY_NPAGE
  KEY_F(1..4)`; a bare ESC is told from a sequence with `FIONREAD` (the sequence arrives whole), and other sequences are dropped.
* Modes: `initscr` saves the termios and always switches the tty's `ECHO` off; with `echo()` (the default) `getch` shows the key itself.
  `cbreak`/`crmode` clear `ICANON`, `raw` also `ISIG` and `IXON`, `nl`/`nonl` set/clear `ICRNL` (untouched until asked), `endwin`
  restores everything, puts the cursor on the last line and writes a newline; the next refresh starts curses mode again and repaints.
  `getnstr` reads key by key whatever the mode.  `nodelay` and `keypad` are global, not per window.  On the cartridge back end all of
  these calls only record the flags.
* `signal()` keeps `SA_RESTART`; v32nix restarts the call.  Only `wgetch` retries on `EINTR`, not stdio (a `sigaction()` handler without
  `SA_RESTART` is how a program interrupts a read).
* stdio: before a blocking read from any terminal descriptor (not only fd 0) all output streams are flushed, so `more01`'s prompt shows.

Tests: `tests/c/t_libc_curses_tty.c` (a fake console that parses the escape sequences, `HOSTED-LIBC=v32nix`), `t_libc_ttyflush.c`.

## 4. Inventory of what the library has

Headers of the C standard library: `assert ctype errno float limits math setjmp signal stdarg stdbool stddef stdint stdio stdlib string time` (and
`inttypes locale`).  `stdio` has the whole printf family (`%a` too) and scanf family; `time` has `strftime ctime asctime
gmtime localtime mktime`; no time zones (UTC); `long long` and `double` are 32 bits.

POSIX: `aio unistd fcntl dirent pwd grp utmp termios signal sys/types sys/stat sys/wait sys/time sys/times sys/select
sys/file sys/ioctl sys/utsname sys/param sys/ipc sys/msg sys/shm sys/sem sys/socket sys/un netinet/in arpa/inet netdb poll pthread strings libgen utime
regex fnmatch glob semaphore sys/uio sys/resource sys/sysmacros`.

Added 2026-12-20 for v32nix D98: `getsid sync killpg tcgetpgrp tcsetpgrp ctermid getpass mknod readv writev getrlimit setrlimit` (`libc/posix3.c`;
`getrlimit` is a fixed table, `setrlimit` can lower a limit but nothing enforces it; `mknod` makes FIFOs, regular files and, for the superuser, character
devices), `fnmatch` and `glob` (no `{a,b}`, no `~`), `regcomp regexec regerror regfree` (POSIX ERE and BRE plus the GNU `\| \+ \? \< \> \b \w \s` and
back-references; a backtracking matcher, so a pathological pattern stops at 600,000 steps with `REG_ESPACE`; a pattern with two or more alternatives or optional
parts is searched exhaustively for the longest match, as POSIX asks), and `sem_init sem_destroy sem_wait sem_trywait sem_post sem_getvalue` (futex based;
process-shared semaphores, `sem_open` and `sem_timedwait` are not there).

Console extras: `v32term curses v32card`.

`getopt_long`/`getopt_long_only` (`<getopt.h>`, no permutation), `realpath` (a kernel without `getcwd` leaves a relative name relative,
normalized), `truncf`/`roundf` and the `int_least*_t`/`int_fast*_t` types were added for v32as on v32nix (2026-10-27). Under a kernel,
`malloc` takes its heap from `sbrk` as it needs it, unless `v32_set_heap` set a region.

**Not provided** (so far): wide characters (`wchar.h`, `wctype.h`), `dlfcn`,
`semtimedop`, POSIX message queues (`mq_open`), `mmap`, `syslog`, `ftw/nftw`, `hsearch`, `langinfo`, `iconv`, `fenv`, `complex`,
sockets beyond one machine (no `sendmsg`/`recvmsg`, `fchdir`, `getservbyname` and `getservbyport` fail), and in `<pthread.h>`: cancellation, thread-specific keys,
`pthread_kill`, `sigwait`, mutex attributes, read-write locks, barriers and spin locks.

## 5. Tests

* `tests/c/t_libc_posix.c`: a fake kernel (descriptors, files, a terminal, directories, processes, signals) behind
  `v32_set_syscall`; over 100 `CHECK`s on stdio on descriptors, `exec*`, `system`, `popen`, `wait`, signals, termios, time
  formatting, the user databases, `utmp`, `getopt`, the environment and the string additions.
* `tests/c/t_libc_posix_bare.c`: the same calls with no kernel.
* `tests/c/t_libc_ipc.c`: System V IPC (message queues, shared memory, semaphores) on a fake kernel (call numbers, arguments, `errno`, `semctl`'s optional argument, `ftok`).
* `tests/c/t_libc_hexfloat.c`: `%a`.
* `tests/molay.py`: the example programs compile, link and assemble.
